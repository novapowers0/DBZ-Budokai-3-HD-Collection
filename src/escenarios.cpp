// dbz3 - ESCENARIOS NUEVOS (altas) y sonda de colision. Ver escenarios.h. US y EU (src/eu_map.h).
//
// Mapa del juego (US):
//   0x82323760  17 registros x 92 B (+0x00 nombre, +0x10 id_mapa, +0x14 id_SE, +0x18 variante,
//               +0x1C/+0x3C dos grupos de objetos de 8 palabras); 0x82323D80 temas (17 + 0).
//   sub_820C26E0(obj): carga el escenario obj+340 (s16): id_mapa -> AFS, G+0 (0x823A3D80) = indice.
//   sub_820C19B0(i):   id_SE del registro i (lo pide sub_821221F8 con el mismo obj+340).
//   Todo lo demas lee el registro con G+0. Por eso basta con traducir en esos dos ganchos el alta
//   (17+) al anfitrion y tener el registro del anfitrion con los datos del alta mientras este cargada.

#include "ports_guard.h"
#include "escenarios.h"
#include "whatif.h"
#include "rueda_esc.h"
#include "escenarios_b2_recursos.h"
#include "b2_transicion.h"
#include "../tests/iw_ap_prueba.h" // conversor AP0..6 ya usado por anim_iw, mismo formato B2
#include "b2_colision.h"
#include "ingame/game_style.h"
#include "ingame/native_ui.h"
#include <rex/filesystem/afs.h>
#include "launcher/launcher_state.h"

#include "clima.h"
#include "iw_minijuegos.h"   // CamaraDelRenderIw
#include "cine.h"      // ZB: camara de la escena del cambio de zona
#include "combate.h"   // ZB: marcador oculto durante la escena
#include "launcher/settings.h"
#include "mods.h"
#include "modo_original.h"   // dia1O: Arreglo() de los interruptores B2 (escenarios_b2_*.inl)
#include "mods_opcionales.h"   // Fase 3: eleccion de musica de combate con L1/R1 en el selector
#include "pasarela.h"   // seguimiento 12c: reproductor ADX de los modos (OirMusicaPs2/CallarMusicaPs2); DS63: AFS de IW
#include "ps2_modelo.h" // DS63: ps2::Escena / ps2::CamaraCombate / ps2::Tex (clima y suelo en mosaico de IW)
#include "region.h"     // seguimiento 12c: HostDataRoot() (carpeta con los .afs del jugador)
#include "suelo_iw.h"   // DS63: altura del terreno para las salpicaduras del clima

#include <set>
#include <algorithm>
#include <array>
#include <bit>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <fstream>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <imgui.h>
#include <rex/hook.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "net/netplay.h"   // frente 12: azar compartido (sin desincronia online)
#include "heroe_api.h"     // HER-06 v2: escenarios premio del Heroe

// Modo opcional "zonas B de B2" (frente 07): al caer por el borde se pasa a la zona B del escenario
// (el mod de la zona B lo declara en su stage.toml con `zona_b = <entrada del escenario A>`).
REXCVAR_DEFINE_BOOL(dbz3_escenarios_base_zona_b, true, "DBZ3/Dev",
                    "Cambio de zona en la Base Red Ribbon B2 (necesita el bin con todas las raices, campos_iw VERSION 18)");
REXCVAR_DEFINE_BOOL(dbz3_escenarios_b2_tres_provisional, false, "DBZ3/Dev",
                    "Diagnostico offline de cortes/camaras parciales de Base, Llanura y Ciudad B2; no son transiciones completas");

// 7/11: transicion de zona del motor B2 en la Llanura (5004), cotejada con el original en PCSX2 (527 vs 526 cuadros, camara a 0,3 %).
// Nieve (409 vs 719 cuadros), Ciudad (rival acaba 147 unidades distinto) y Base (sin reaccion 22 en la pared) siguen apagadas.
REXCVAR_DEFINE_BOOL(dbz3_b2_transicion_llanura, true, "DBZ3/Dev",
                    "Cambio de zona a mitad de combate en la Llanura B2 (motor B2 cotejado con el original)");

// B2BRILLO 13/12: la salida de video PAL de B2 multiplica TODA la imagen por 0xE5/255 (PMODE ALP sobre negro, FUN_0014aea0
// b2.c:46660; el VSync lo reescribe en cada cuadro). En el combate en escenarios de B2 no se aplicaba.
REXCVAR_DEFINE_BOOL(dbz3_b2_combate_alp, false, "DBZ3/Dev", "Escenarios de B2 en combate: brillo de salida PAL (x229/255)");

REXCVAR_DEFINE_BOOL(dbz3_escenarios_zonas_b, true, "DBZ3/Mods",
                    "Al caer por el borde se pasa a la zona B del escenario (si su mod la trae; "
                    "stage.toml `zona_b`; desactivado = el ring out acaba el combate como siempre)");

// ZB 25/10: el cambio de zona de B2 como en el original: marcador fuera, camara de escena (los clips #AMC del suceso de B2) y
// el cambio dentro de la escena. Apagada = corte directo como antes (X1esc).
REXCVAR_DEFINE_BOOL(dbz3_escenarios_zona_escena, true, "DBZ3/Mods",
                    "Al pasar de zona en los escenarios de B2, escena de camara del original (stage.toml `zona_escena`); "
                    "apagado = corte directo");

// CAM-INICIO 5/12: camara de presentacion propia de los escenarios AÑADIDOS (cam_inicio.bin del mod, tools/cam_inicio.py).
// Apagada = la del donante, como siempre. Nunca toca los escenarios de serie.
REXCVAR_DEFINE_BOOL(dbz3_escenarios_cam_inicio, true, "DBZ3/Mods",
                    "Camara de presentacion propia en los escenarios anadidos (B1/B2/IW) | Own opening camera for added stages (off = donor camera)");

// solESC2 31/10: reloj verificado en nieve, sin regresion visual frente a la
// camara parcial anterior. No porta el guion B2 ni habilita escenas online.
REXCVAR_DEFINE_BOOL(dbz3_escenarios_zona_paso_guest, true, "DBZ3/Dev",
                    "Experimental: avanzar la camara parcial de nieve B2 con pasos del guest y conservar ki");

// X1esc 23/10: IMITACION 2D de la nieve de B2 en Montanas nevadas (el port aun no lanza los emisores #ACE de B2: B3 no tiene el
// builtin 0x96). Apagada: la norma es portar, no imitar.
REXCVAR_DEFINE_BOOL(dbz3_nieve_propia, false, "DBZ3/Dev",
                    "Copos 2D sobre Montanas nevadas (B2) mientras no haya emisores 3D (experimental)");
// DS63: clima/polvo/destellos y suelo en mosaico de IW, con los datos del stage.toml (campos_iw.py). Los campos de
// IW que se convierten no traen clima en el original (sus #AMB no llevan #AME de RAIN/Sand Dust y su montaje de
// minijuego no pasa por Stage_SetupObjectsWithClimate), asi que estas lineas no aparecen en sus stage.toml; quedan
// para las altas que si lo declaren (escenarios de combate de IW y mods).
REXCVAR_DEFINE_BOOL(dbz3_iw_nieve_sin_halo, true, "DBZ3/Mods",
                    "Copo de nieve sin borde en la ruta sin textura y con profundidad.");
REXCVAR_DEFINE_BOOL(dbz3_clima_iw, true, "DBZ3/Mods",
                    "Clima de IW de los escenarios que lo declaren en stage.toml (`clima`/`polvo`: lluvia, nieve, polvo)");
REXCVAR_DEFINE_BOOL(dbz3_destello_iw, true, "DBZ3/Mods",
                    "Destellos (lens flare) de IW de los escenarios que declaren `destello` en stage.toml");
REXCVAR_DEFINE_BOOL(dbz3_mosaico_iw, true, "DBZ3/Mods",
                    "Suelo en mosaico de IW (47 copias, rejilla 450) cuando el alta declara `mosaico`");

// Frente 12: escenario nuevo en cada revancha cuando el combate salio de la casilla "?" (aleatorio).
REXCVAR_DEFINE_BOOL(dbz3_escenarios_repetidos, false, "DBZ3/Mods",
                    "Muestra en el selector del Duelo los escenarios anadidos que son el mismo lugar que uno nativo "
                    "(res/datos/escenarios_repetidos.toml); de serie se ocultan. Al reiniciar");
// SLOTS_ESC-03: hasta 238 escenarios nuevos (255-17) en vez de 110. El juego lee el byte del registro elegido CON SIGNO
// (sub_820FFA80): 128..255 le llegan como -128..-1 a obj+340; el gancho de sub_820C26E0 los devuelve a 128..255.
// Pasar de 238 obligaria a sacar el registro del byte (y a mandarlo aparte en el online): no se hace.
// SLOTS_ESC-03 (A/B): false = no liberar nada nuestro del selector (tabla, copias de sprite, #AZT): la fuga de antes.
REXCVAR_DEFINE_BOOL(dbz3_esc_liberar, true, "DBZ3/Dev",
                    "Libera la tabla de sprites, las copias y los #AZT de las altas del selector de escenarios (A/B)");
REXCVAR_DEFINE_BOOL(dbz3_escenarios_no_jugables, false, "DBZ3/Mods",
                    "Muestra en el selector del Duelo los escenarios anadidos que no son jugables "
                    "(res/datos/escenarios_no_jugables.toml); de serie se ocultan. Al reiniciar");
// ESC-JUGABLES 12/11: encendido de serie (200 altas con 238 PASS: selector, vuelta entera y combate).
REXCVAR_DEFINE_BOOL(dbz3_escenarios_238, true, "DBZ3/Mods",
                    "Permite hasta 238 escenarios anadidos (apagado: 110). Al reiniciar");
// SLOTS_ESC-04: con mas altas que casillas (rueda desplazada) el "?" del juego solo elige entre las 23 que muestra la rueda.
// ESC-JUGABLES 12/11: encendido de serie (200 altas, casilla ? -> "entre todos" y combate PASS).
REXCVAR_DEFINE_BOOL(dbz3_esc_azar_todos, true, "DBZ3/Mods",
                    "El escenario \"aleatorio\" (casilla ?) del Duelo elige entre TODOS los visibles (0..10 y todas las "
                    "altas), no solo entre los que muestra la rueda; online con la semilla compartida");
REXCVAR_DEFINE_BOOL(dbz3_escenarios_revancha_aleatoria, false, "DBZ3/Mods",
                    "Con el escenario \"aleatorio\" del Duelo (casilla ?), cada revancha carga un escenario "
                    "distinto de los visibles (0..10 y las altas); online el azar sale de la semilla compartida");
// SLOTS_ESC-09: la pista que un alta declara en su stage.toml (`musica` = entrada de adx_usa.afs) suena tambien
// en el combate, no solo en la vista previa del selector (asi la previa y la pelea son la misma pista). Solo si
// dbz3_musica_combate es "original" (si el jugador eligio otra, manda su eleccion). Apagada: igual que antes.
REXCVAR_DEFINE_BOOL(dbz3_escenario_musica_combate, false, "DBZ3/Mods",
                    "La pista `musica` del escenario (stage.toml, entrada de adx_usa.afs) suena tambien durante el "
                    "combate; la vista previa del selector es esa misma pista");

// Seguimiento 12c (studies 4): vista previa de la musica de combate en el selector del Duelo (la del
// escenario que se esta mirando). Reutiliza el reproductor ADX de los modos de PS2 (pasarela_b1.cpp).
REXCVAR_DEFINE_BOOL(dbz3_selector_musica, true, "DBZ3/Mods",
                    "Al mover el cursor en el selector del Duelo suena la musica de combate del escenario "
                    "(ADX de la copia del jugador); se corta al salir del selector");
// SEL02: con la vista previa encendida, callar la mezcla del juego (su musica de menu y los efectos) mientras
// suena la pista del escenario, para que se oiga SOLO la del escenario. Se restaura al cambiar de casilla, al
// apagar la cvar o al salir. Apagado de serie; guarda y devuelve `audio_gain` (no toca el TOML del jugador).
REXCVAR_DEFINE_BOOL(dbz3_selector_musica_aislada, true, "DBZ3/Mods",
                    "Con la vista previa de musica del selector, calla el audio del juego mientras suena la "
                    "pista del escenario (se restaura al salir)");
// SLOTS_ESC-08: aislar sin audio_gain (solo US).
REXCVAR_DEFINE_BOOL(dbz3_selector_musica_solo_adx, false, "DBZ3/Mods",
                    "Al aislar la vista previa, calla solo la musica del menu (ADX) y deja los efectos del cursor");

namespace dbz3::hub { bool OwnBattle(); }
namespace dbz3::net { void InyectarPad(uint32_t usuario, int32_t botones); }   // net/netplay_hooks.cpp (-1 = el mando de verdad)

namespace dbz3::escenarios {
static void CrearClimaPanel();
namespace {

// EU 0x1DB560 Task_FogEndIfFlagged y 0x1DB5D0 Task_FogBeginIfFlagged: el cambio
// de estado de niebla pertenece al motor gráfico; los escenarios de B3 usan el
// estado de niebla común (src/clima.cpp), no tareas de escenario PS2.
// EU 0x1DE830 Stage_RemoveObjectRender, 0x1DF010 Stage_RegisterObjectRender y
// 0x1DF100 Stage_RegisterExtraObjectRenders: administración del render de objetos
// del motor PS2. Las altas de B3 entregan los modelos al cargador/renderizador B3;
// no existe aquí una lista PS2 equivalente que deba replicarse.
// EU 0x1DF260 s_Static, 0x1DF4A0 Stage_ProcessStaticObjects y
// 0x1DF7C0 Stage_CallStageSpecificFunc: colas/callbacks de objetos propios del
// motor PS2; las altas usan el flujo de carga estándar de B3, sin callbacks IW.
// EU 0x1E03C0 Stage_LinkAllTextureRefs, 0x1E0560 Stage_CreateAnimData,
// 0x1E0640 Stage_FreeResources y 0x1E09A0 Stage_ParseLoadedBundle: enlazado,
// animación, liberación y parseo de recursos son responsabilidades del cargador
// del motor B3. No se duplica el ciclo de vida de recursos PS2 en las altas.
// EU 0x1E0DA0 Stage_DrawClearAndSetFog: limpieza y estado de niebla son parte del
// pase gráfico común de B3; la personalización de niebla de altas ya se aplica en
// Activar() y en el estado de escenario, sin reproducir el pase GS de PS2.
// DS40 25/10: las animaciones del escenario (UV, material y objetos dinámicos) SÍ se
// reproducen aquí, cuadro a cuadro, sobre los datos que el conversor deja en stage.toml
// (capas/capa/arrastre del #MCF, material/matclave y dinamico del #MIF): ver PasoCapas.
// Lista de trabajo y qué bloque del original lee cada cosa: docs/ENTREGAS/DS40/INFORME.md.
// DS58 26/10 (auditoria LUNA_ESCEN0): lo anterior es sustitucion por el motor/cargador de B3 (y por la niebla
// comun de clima.cpp), no una copia de las listas PS2. La unica parte visible que se corrige aqui es la niebla
// del campo: el #MCF guarda color +0x1C y CUATRO floats +0x20/+0x24/+0x28/+0x2C (Stage_ParseResourceBundle
// 0x307060 los copia a cdb8+0x63c..0x64c y el dibujo llama a FUN_0012c920/960/930); la entrada de niebla de B3
// es [color, +4, +8, ini+12, fin+16] y sub_820C2058 lee los cuatro. Ahora se copian tambien +0x20/+0x24 a
// +4/+8, el color va como 0x00RRGGBB (las entradas nativas de B3 lo son; antes se escribia RRGGBBAA y los canales
// se corrian) y un campo sin #MCF (880) usa los valores por defecto del original (World_CharactersMiscContent
// 0x307410 l.394839-844: blanco, 0/255, 1000..2000) en vez de leer el #AMT hijo 0 (niebla negra 0..0).


constexpr dbz3::GA kRecs = 0x82323760, kTemas = 0x82323D80;
constexpr uint32_t kRec = 92;
constexpr int kAnfitrion = 16;   // R&R BASE: grupos de objetos vacios y tema generico
// Estado del escenario cargado (clima.cpp): G+0 = registro, G+0x20 = #ZDD cargado, G+0x40 = objeto/zona
// activa (el motor la llama "variante"), G+0x4C = banderas. El cambio de zona del motor la cambia.
constexpr dbz3::GA kG = 0x823A3D80;

// Ring out (medido, tagteam.cpp DBZ3_TEST_RINGOUT): el aviso mgr+35569 = hueco del ganador + 1 lo pone
// el juego al caer alguien del ring y sub_820FD678 (cada fotograma de la pelea) lo da como fin (motivo 4).
constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
constexpr uint32_t kAvisoRing = 35569;
constexpr uint32_t kEstadoCombate = 35128;   // mgr+35128: 4 = pelea, 5 = fin (modos.cpp, tagteam.cpp)

// X1esc 23/10: cielo y nubes de los campos de IW derivan (UV): `nubes = "firma hex (3 ventanas de 44 B),n ventanas,du,dv,tam #ZDD"`
// en stage.toml (mod center hd/campos_iw.py). Se halla la firma en el #ZDD cargado del guest y se suma du, dv por cuadro (a 60 Hz)
// a los UV (+36/+40 de cada ventana BE): la GPU lee los vertices de la memoria del guest en cada dibujo.
// DS40 25/10: la deriva sale del #MCF del campo (8 capas), no de una pareja suelta: ver Capa / PasoCapas.
struct Capa {
  float u = 0, v = 0, px = 0, py = 0;   // #MCF: base u/v por cuadro y arrastre por unidad de camara
  float acc_u = 0, acc_v = 0;           // estado en [0,1) (el original lo guarda en iRam0049cdb8+0x5f0)
};
struct Nube {
  std::vector<uint8_t> firma;
  uint32_t n = 0, tam = 0, guest = 0;
  int capa = -1;                          // capa del #MCF que la mueve (-1 = mod viejo: usa du/dv del propio nubes)
  float du = 0, dv = 0, px = 0, py = 0;
  float acc_u = 0, acc_v = 0;
  // EU 0x1E2880 Stage_DrawCameraFollowModel: el cielo se dibuja trasladado a (camara.x, 0, camara.z). `sigue` = 1 en
  // la pieza de cielo (campos_iw.py CIELO); `off_*` = traslacion ya escrita en sus ventanas (delta por cuadro).
  // DIFIERE LUNA_ESCEN2_0 (DS64): el port traduce la traslacion con la camara; la evaluacion UV y la niebla que el
  // original delimita alrededor de este dibujo son del pase GS de PS2 y las lleva B3 (src/clima.cpp sub_820C2058).
  int sigue = 0;
  float off_x = 0, off_y = 0, off_z = 0;
  bool en_vb = false;   // guest ya apunta al bufer de vertices que lee la GPU
  float k = 1;          // escala alrededor de la camara (la cupula y las nubes, al plano lejano del #MCF)
  bool Cupula() const { return capa == -2; }
  bool Fondo() const { return sigue || (capa >= 0 && capa < 4); }   // capas 4..7: agua y lava del terreno (0x610)
};
// EU 0x1DD590 Anim_StepMaterialAnim: pista de color de material con bucle; claves en cuadros (RGBA8).
struct MatClave { uint32_t f = 0, rgba = 0; };
struct Material {
  std::vector<uint8_t> firma;   // primeros 16 B del registro de material del #AWG (incluye su color)
  uint32_t tam = 0, guest = 0, frames = 1;
  std::vector<MatClave> claves;
  float t = 0;
};
// EU 0x1DEF90 Stage_ProcessDynamicObjects / EU 0x1DED90 s_Dynamic: objetos que el original crea por nombre (#MIF).
struct Dinamico {
  int modelo = 0, rejilla = 0;
  std::string nombre;
  float x = 0, y = 0, z = 0;
};
// DS73 26/10: OBJETO ANIMADO UV DEL ESCENARIO (#MTA) — las auditorias LUNA_SESC0/1/2 lo devolvieron a falta
// (0x1E2ED0 Stage_CreateAnimUVObject, 0x1E2C60 Stage_AnimObjectUpdateUVScroll, 0x1E2DF0 Stage_AnimObjectDraw,
// 0x1DD2D0 Task_UvAnimCopyStateToGlobals, 0x1DD310 Task_UvAnimEvalChannels, 0x1DD3B0 Anim_SetUvAnimFlag y
// 0x1DDD80 Task_RunUpdateCallbacksFlag2800).
// Formato del #MTA (decomp 0x1BB120 UvAnim_RelocateData y 0x1BAB60 UvAnim_EvalChannel): +4 n.o de canales, +8 offset
// de la tabla; canal = 0x80 B: 6 descriptores de 16 B {+0 n.o de claves, +4 cuadros del bucle, +8 offset de claves,
// +0xC valor por defecto}; las claves van a 16 B {+0 cuadro i32, +4 valor f32}. Los descriptores 4 y 5 son la deriva
// u/v por cuadro; 0..3 la matriz UV. El estado vivo es un vector de 8 floats por canal: [0..5] valores evaluados,
// [6..7] acumuladores u/v (EvalChannel suma [4]/[5] y quita la parte entera, l.155090-155114).
// `uvobjeto`/`uvcanal` (campos_iw.py y stage.toml) entregan lo que el paquete trae; si el modelo no viaja en el
// alta, el objeto queda en estado y no toca vertices (se avisa una vez), que es lo mismo que ver el original.
struct UvClave { int32_t f = 0; float v = 0; };
struct UvCanal {
  int32_t nk[6] = {};
  int32_t bucle[6] = {};
  float defecto[6] = {};
  std::vector<UvClave> claves[6];
};
struct ObjetoUv {
  int entrada = 1;                    // entrada (0,1) del escenario (Stage_CreateAnimUVObject l.185062)
  uint32_t mascara = 0;               // canales activos en el buffer UV (uRam0049ca34)
  uint32_t flags = 0x100;             // Stage_CreateAnimUVObject: MapLoader con 0x100 (l.185081-185086)
  std::vector<UvCanal> canales;
  float estado[0x16][8] = {};         // 8 floats por canal, como iRam0049ca38*0x200+0x4c8410
  float aplicado_u[0x16] = {};        // ultimo u/v escrito en las ventanas (se aplica el delta, no se acumula)
  float aplicado_v[0x16] = {};
  float tiempo = 0;                   // fRam0049c7dc acumulado en cuadros (Stage_UpdateObjAnims l.394132)
  uint32_t zdd = 0, guest = 0, n = 0; // ventanas del #ZDD localizadas por `firma` (opcional, para aplicar UV)
  std::vector<uint8_t> firma;
  bool avisado = false;
};
// DS63: clima de IW. Los emisores del original no son #AME del paquete: ClimateScript (EU 0x1E2150) usa las
// definiciones de ELF 0x44B4F0/0x44B540 ("SNOW": caja 30x30, base -200; +0x44B570 color 0.7/0.6/0.5, tam 1.0,
// 0.3..3.5, 102 particulas) y Rain/SnowToTheGroundEffect (EU 0x1E1FC0, efecto "Sand Dust" 0x493E08 que son las
// salpicaduras del suelo). El port los reproduce con los mismos numeros; el atlas (si el stage.toml lo trae) sale
// del AFS de IW del jugador (pasarela::AfsPs2 + ps2::TexturaAmt).
struct ClimaP {
  std::string tipo;        // snow | rain | dust
  uint32_t n = 0;          // particulas vivas
  float tam = 1.0f;        // medio tamano en unidades de IW
  float vel = 60.0f;       // caida por segundo
  float area = 900.0f;     // lado del volumen alrededor de la camara
  float alto = 400.0f;     // altura de emision sobre el suelo
  uint32_t color = 0xFFFFFF;
  float viento = 0.0f;     // deriva horizontal por segundo
  uint32_t afs = 0, hijo_amt = 0, tex = 0;   // atlas opcional (entrada del DATA_CMN de IW, hijo #AMT, textura)
};
// EU 0x1DE690 s_LensFlare / EU 0x1E24E0 Stage_SetupObjectsLensFlareB: el destello es un objeto "LensFlare"
// (0x493D58) que se dibuja en pantalla; la tabla de escalas/colores por escenario esta en ELF 0x44A5E0 (16 B por
// entrada: tamano, distancia, intensidad, alfa). El port lo pinta con la camara del combate.
struct DestelloP {
  float x = 0, y = 200, z = 0;   // posicion del sol/luz en el mundo
  float tam = 60.0f;
  uint32_t color = 0xFFFFFF;
  uint32_t afs = 0, hijo_amt = 0, tex = 0;
};
// EU 0x1E2590 Stage_DrawTiledGround: el suelo se dibuja 47 veces en una rejilla de 450 alrededor de la camara
// (tabla ELF 0x44B5B0, 47 vectores xyz). El port solo lo activa si el stage.toml trae el modelo original; asi no
// duplica el terreno ya convertido de los campos.
struct MosaicoP {
  bool on = false;
  float paso = 450.0f;
  uint32_t afs = 0, amb_hijo = 0, amo = 0, amt = 0;
  int variante = 0;
};
// Mismo contrato de títulos y atlas de diez texturas de ESCENARIOS29.
constexpr const char* kTituloIdioma[6] = {"titulo_ja", "titulo_de", "titulo_fr", "titulo_es", "titulo_it", "titulo_pt"};
int ColumnaIdioma(int idioma) { return idioma >= 2 && idioma <= 6 ? idioma - 2 : idioma == 9 ? 5 : -1; }
struct Alta {
  std::string mod, nombre, titulo;   // nombre: el del registro (<= 15); titulo: el del rotulo
  std::string titulos[6];
  bool repetida = false;
  uint32_t entrada = 0, id_se = 45, menu = 0;   // menu: #AZT con la bola, la vista y el rotulo (selector)
  int tema = 16;
  int variante = -1;   // 12b: registro alternativo al mantener Circle en el selector (-1 = el mismo que `entrada`)
  int musica = -1;     // 12c: entrada ADX (adx_usa.afs) de la musica de combate para la vista previa (-1 = no)
  bool niebla = false;   // R8: niebla propia (campos de IW: la del #MCF), "RRGGBB,inicio,fin[,fogA,fogB]" en stage.toml
  uint32_t niebla_color = 0;
  float niebla_ini = 0, niebla_fin = 0;
  // DS58: los dos floats de la niebla del #MCF (+0x20/+0x24). Entran en la entrada de niebla de B3 en +4/+8
  // (sub_820C2058 -> sub_820856B8); sin ellos se quedaban los del registro anfitrion.
  float niebla_a = 0, niebla_b = 0;
  bool niebla_extra = false;
  uint32_t escena = 0;   // ZB: clips de camara de la escena del cambio de zona (ultimo #ACC del objeto 0); 0 = corte directo
  std::string transicion_b2;   // solGP1: recurso original separado; nunca confundir trayectoria con cámara
  uint32_t zona_b = 0;   // frente 07: esta alta es la zona B del alta cuya `entrada` es este numero (0 = no)
  std::vector<Nube> nubes;   // X1esc: deriva UV del cielo y las nubes (campos de IW)
  // DS40: animacion del escenario (campos de IW). `capas` = 8 capas UV del #MCF; `arrastre` = el original le pasa el
  // movimiento de la camara a Node_ScrollBackgroundUV (solo los minijuegos de vuelo; los de campo pasan 0).
  bool arrastre = false;
  uint32_t capa_flags = 0;
  float capa_ex = 0, capa_ey = 0;
  std::vector<Capa> capas;
  std::vector<Material> mats;
  std::vector<Dinamico> dinamicos;
  std::vector<ClimaP> climas;   // DS63: clima/polvo/particulas del escenario (stage.toml `clima`/`polvo`)
  std::vector<DestelloP> destellos;   // DS63: lens flare (stage.toml `destello`)
  MosaicoP mosaico;   // DS63: suelo en mosaico (stage.toml `mosaico`)
  std::string setup;   // DS63: funcion de montaje del original ("Stage_SetupObjectsWithClimate", ...)
  int variante_escena = 0;   // DS73: iRam004db2c0 de la tabla 0x44ABC4+4 (0/1); decide clima, polvo y objeto global
  bool usa_clima = false;    // DS73: Stage_SetupObjectsWithClimate/SandDust, variante 1
  bool usa_polvo = false;    // DS73: Stage_SetupObjectsWithSandDust, variante 0
  bool usa_global = false;   // DS73: w_s_Global(0) (Stage_SetupObjects variante 0 / GlobalVar1 variante 1)
  bool usa_destello = false; // DS78: el setup llama a s_LensFlare (0x1DE690) segun la tabla 0x44B1D0
  std::vector<ObjetoUv> uvobjetos;   // DS73: objetos animados UV del escenario (#MTA)
  std::string uvanim;   // #MTA del campo (animacion UV de un modelo): resumen informativo
  bool oculta = false;   // fuera del selector del Duelo (campos de IW: solo para sus minijuegos); `selector = false`
  std::string origen;    // juego de origen para el selector (B1, B2, IW, SB) o "Mod"; de origen.txt del mod
};
rex::memory::Memory* g_mem = nullptr;
std::vector<Alta> g_altas;
// El prefijo sigue siendo exactamente el catálogo público anterior, ocultos incluidos.
// La cola sólo se direcciona desde el selector local. No amplía HUB, historias ni red.
size_t g_publicas = 0;
bool g_exceso = false;
int TotalLocal() { return kSerie + int(g_altas.size()); }
std::vector<int> g_azar_local;  // sólo hilo del juego, sobrevive al cierre hasta la revancha
bool g_elegido_local = false;
uint32_t g_visibles = 0;   // altas con casilla en el selector: las primeras de g_altas (las ocultas van al final)
std::atomic<int> g_reg_sel{-1};   // registro que mira el cursor del selector (hilo del juego -> interfaz)
std::atomic<int> g_pos_sel{0}, g_cuantos{0};   // desplazamiento continuo del selector: posicion y total (0 = no hace falta)
int g_activa = -1;               // alta puesta en el registro anfitrion (-1 = ninguna)
bool g_b2_leido = false;
b2::Recurso g_b2;
bool g_zona_motor = false;       // X1esc: PasarZonaB llama al cambio de zona del motor (el gancho de sub_820CC6C0 lo deja pasar)
uint8_t g_orig[kRec];            // registro original del anfitrion
uint32_t g_orig_tema = 0;
constexpr dbz3::GA kNieblas = 0x823232A0;   // entradas de niebla de 20 B (color, 2 floats, inicio, fin): clima.cpp
uint32_t g_niebla = 0;                       // entrada de niebla prestada mientras el alta esta puesta (0 = ninguna)
uint8_t g_orig_niebla[20];
uint32_t g_obj_combate = 0;                  // obj del escenario del combate (sub_820C26E0): para recargarlo
int g_fondo = -1;                            // bit 0 de G+0x4C guardado mientras el fondo esta apagado (-1 = sin guardar)

std::string Limpia(std::string s) {
  const auto h = s.find('#');
  if (h != std::string::npos && s.find('"') == std::string::npos) s.resize(h);
  while (!s.empty() && std::strchr(" \t\r", s.front())) s.erase(0, 1);
  while (!s.empty() && std::strchr(" \t\r", s.back())) s.pop_back();
  return s;
}

std::string Valor(const std::string& v) {
  std::string s = Limpia(v);
  if (!s.empty() && s.front() == '"') {
    const auto z = s.find('"', 1);
    return s.substr(1, z == std::string::npos ? std::string::npos : z - 1);
  }
  const auto h = s.find('#');
  return Limpia(h == std::string::npos ? s : s.substr(0, h));
}

void Restaurar(uint8_t* base) {
  if (g_activa < 0) return;
  std::memcpy(base + kRecs + kAnfitrion * kRec, g_orig, kRec);
  REX_STORE_U32(kTemas + 4 * kAnfitrion, g_orig_tema);
  if (g_niebla) std::memcpy(base + g_niebla, g_orig_niebla, sizeof(g_orig_niebla));
  g_niebla = 0;
  g_activa = -1;
}

}  // namespace
bool NieblaPropia() { return g_niebla != 0; }
namespace {

void MarcarUvAnim(ObjetoUv& o);   // definida con las funciones UV (mas abajo)

// EU 0x1E1B40 Stage_SetupObjects: orden del original s_Ground -> estaticos -> extras -> dinamicos -> Stub (vacio) ->
// w_s_Global(0) solo en la variante 0. El conversor ya monta suelo, estaticos y extras en el #ZDD del alta; aqui se
// decide que piezas de este fichero se activan (clima, polvo, destellos y objeto global) con la variante real de la
// tabla 0x44ABC4+4, que stage.toml guarda en `variante_escena`.
// EU 0x1E2470 Stage_SetupObjectsGlobalVar1: mismo orden, pero w_s_Global(0) solo en la variante 1.
// EU 0x1E1E90 Stage_SetupObjectsWithClimate: variante 1 ClimateScript; variante 0 w_s_Global(0).
// EU 0x1E23C0 Stage_SetupObjectsWithSandDust: variante 1 ClimateScript; variante 0 w_s_Global(0) + s_Sand_Dust.
// EU 0x1E1BA0 Stage_SetupObjectsWithLensFlare: s_LensFlare SIEMPRE; w_s_Global(0) solo en la variante 0.
// EU 0x1E24E0 Stage_SetupObjectsLensFlareB: s_LensFlare SIEMPRE; variante 0 w_s_Global(0), variante 1 w_s_Global(2).
// EU 0x1E30C0 Stage_SetupObjectsAnimUV: s_LensFlare SIEMPRE; variante 1 objeto UV + w_s_Global(2), variante 0 oculta.
// EU 0x1E3530 Stage_UpdateObjectsAndClimate: variante 1 ClimateScript; variante 0 w_s_Global(2) (sin global(0)).
// EU 0x1E3760 Stage_UpdateObjectsClimateLensFlare: variante 1 ClimateScript; variante 0 s_LensFlare + s_Sand_Dust.
// EU 0x1E4160 Stage_UpdateObjectsLensFlareFileIndex: s_LensFlare SIEMPRE; variante 0 w_s_Global(0) + objeto UV (3,1).
// DS78: el clima NO se monta por el simple hecho de declararlo; solo los setups que llaman a ClimateScript/
// s_Sand_Dust lo encienden (antes un `clima`/`polvo` en un Stage_SetupObjects o LensFlareB se dibujaba de mas).
void MontarObjetos(Alta& a) {
  const std::string& s = a.setup;
  a.usa_clima = a.usa_polvo = a.usa_global = a.usa_destello = false;
  if (s == "Stage_SetupObjectsGlobalVar1") {
    a.usa_global = a.variante_escena == 1;
  } else if (s == "Stage_SetupObjects") {   // 0x1E1B40: sin clima ni polvo
    a.usa_global = a.variante_escena == 0;
  } else if (s == "Stage_SetupObjectsWithClimate") {
    a.usa_clima = a.variante_escena == 1;
    a.usa_global = a.variante_escena == 0;
  } else if (s == "Stage_SetupObjectsWithSandDust") {
    a.usa_clima = a.variante_escena == 1;
    a.usa_polvo = a.variante_escena == 0;
    a.usa_global = a.variante_escena == 0;
  } else if (s == "Stage_SetupObjectsWithLensFlare" || s == "Stage_SetupObjectsLensFlareB") {
    a.usa_destello = true;                  // s_LensFlare se llama en las dos variantes
    a.usa_global = a.variante_escena == 0;  // la variante 1 de LensFlareB usa w_s_Global(2), no modelado [H]
  } else if (s == "Stage_SetupObjectsAnimUV") {
    a.usa_destello = true;                  // s_LensFlare se llama en las dos variantes
  } else if (s == "Stage_UpdateObjectsAndClimate") {
    a.usa_clima = a.variante_escena == 1;   // variante 0: w_s_Global(2), no global(0)
  } else if (s == "Stage_UpdateObjectsClimateLensFlare") {
    a.usa_clima = a.variante_escena == 1;
    a.usa_polvo = a.variante_escena == 0;
    a.usa_destello = a.variante_escena == 0;   // s_LensFlare solo en la variante 0
  } else if (s == "Stage_UpdateObjectsLensFlareFileIndex") {
    a.usa_destello = true;                  // s_LensFlare en las dos variantes
    a.usa_global = a.variante_escena == 0;
  } else if (s == "s_Ground" || s == "s_Trs_Ground") {
    // Solo suelo (y cielo en s_Trs_Ground): sin global ni clima; el resto lo pone el #ZDD convertido.
  } else {   // setup desconocido: como Stage_SetupObjects (0x1E1B40), sin clima
    a.usa_global = a.variante_escena == 0;
  }
  for (ObjetoUv& o : a.uvobjetos) MarcarUvAnim(o);   // Stage_CreateAnimUVObject: Anim_SetUvAnimFlag
  REXLOG_INFO("dbz3 escenarios: montaje '{}' variante {} -> suelo/estaticos/extras/dinamicos, clima {}, polvo {}, "
              "destello {}, global {}, objetos UV {}",
              s.empty() ? "Stage_SetupObjects" : s, a.variante_escena, a.usa_clima, a.usa_polvo, a.usa_destello,
              a.usa_global, a.uvobjetos.size());
}

void Activar(uint8_t* base, int v) {
  if (g_activa == v) return;
  Restaurar(base);
  Alta& a = g_altas[size_t(v - kSerie)];
  g_b2 = {};
  g_b2_leido = false;
  const uint32_t rec = kRecs + kAnfitrion * kRec;
  std::memcpy(g_orig, base + rec, kRec);
  g_orig_tema = REX_LOAD_U32(kTemas + 4 * kAnfitrion);
  const uint32_t tema = REX_LOAD_U32(kTemas + 4 * uint32_t(a.tema));
  const uint32_t ni = REX_LOAD_U32(rec + 0x1C + 4);   // entrada de niebla del anfitrion (grupo 0)
  std::memset(base + rec, 0, kRec);                 // sin grupos de objetos (como R&R BASE)
  std::strncpy(reinterpret_cast<char*>(base + rec), a.nombre.c_str(), 15);
  REX_STORE_U32(rec + 0x10, a.entrada);
  REX_STORE_U32(rec + 0x14, a.id_se);
  REX_STORE_U32(kTemas + 4 * kAnfitrion, tema);
  if (a.niebla && ni < 64) {   // R8: la del alta en la entrada del anfitrion (se devuelve en Restaurar)
    g_niebla = kNieblas + ni * 20;
    std::memcpy(g_orig_niebla, base + g_niebla, sizeof(g_orig_niebla));
    uint32_t ini, fin;
    std::memcpy(&ini, &a.niebla_ini, 4);
    std::memcpy(&fin, &a.niebla_fin, 4);
    // El toml lo lleva RRGGBB; la entrada de B3 es 0x00BBGGRR, como el #MCF (sin girarlo el turquesa salia amarillo).
    REX_STORE_U32(g_niebla, (a.niebla_color & 0xFF) << 16 | (a.niebla_color & 0xFF00) | a.niebla_color >> 16);
    REX_STORE_U32(g_niebla + 12, ini);
    REX_STORE_U32(g_niebla + 16, fin);
    // +4/+8 = intensidad minima y maxima de la niebla (0..255), las mismas que +0x20/+0x24 del #MCF. La entrada del
    // anfitrion (la 19) las trae a 0/0: sin escribirlas la niebla de los campos de IW se pedia con intensidad 0.
    // El par de los stage.toml viejos se ignora: unos lo llevan crudo y otros complementado.
    (void)a.niebla_extra;
    const float fa = 0.0f, fb = 255.0f;   // el #MCF del 900 pide 10 de 255 al empezar; los demas, 0
    std::memcpy(&ini, &fa, 4);
    std::memcpy(&fin, &fb, 4);
    REX_STORE_U32(g_niebla + 4, ini);
    REX_STORE_U32(g_niebla + 8, fin);
    REX_STORE_U32(rec + 0x1C + 4, ni);   // variantes 0 y 1
    REX_STORE_U32(rec + 0x3C + 4, ni);
  }
  g_activa = v;
  MontarObjetos(a);
  REXLOG_INFO("dbz3 escenarios: alta {} '{}' (mod {}) en el registro {}: entrada {}, id_se {}, tema {}", v,
              a.nombre, a.mod, kAnfitrion, a.entrada, a.id_se, a.tema);
}

// Indice que debe ver el juego: el anfitrion para un alta; de serie tal cual (y el anfitrion vuelve a
// ser el original si estaba prestado).
int Traducir(uint8_t* base, int i) {
  // Tanto la carga como id_SE pasan por aqui. La historia sigue guardando el 14.
  if (i == 14 && !dbz3::net::Session::Get().active() && dbz3::whatif::RecuerdoDeBardock()) {
    const int nave = dbz3::escenarios::PorMod("Nave de Freezer");
    if (nave >= kSerie && nave < Total()) i = nave;
  }
  if (i >= kSerie && i < (g_elegido_local && !dbz3::net::Session::Get().active() ? TotalLocal() : Total())) {
    Activar(base, i);
    return kAnfitrion;
  }
  if (i >= 0 && i < kSerie) Restaurar(base);
  return i;
}

// Frente 07: obj del escenario del combate (lo da sub_820C26E0), para poder recargar el escenario al
// pasar de zona (como hace el juego original de B2 al caer por el borde: recarga el escenario sin tocar
// el combate, FUN_001b95b0 en b2.c).
void RecordarObj(uint32_t obj) { g_obj_combate = obj; }

// Registro del alta que es la zona B del alta v (su stage.toml lleva `zona_b = entrada de v`), o -1.
int ZonaBDe(int v) {
  if (v < kSerie || v >= TotalLocal()) return -1;
  const uint32_t entrada = g_altas[size_t(v - kSerie)].entrada;
  const size_t limite = g_elegido_local && !dbz3::net::Session::Get().active() ? g_altas.size() : g_publicas;
  for (size_t k = 0; k < limite; ++k)
    if (g_altas[k].zona_b == entrada) return kSerie + int(k);
  return -1;
}

// ---------------------------------------------------------------------------------------------------------------------
// ZB 25/10: ESCENA del cambio de zona. El #SPX original de B2 hace: camara clip 0 (el suceso) -> al acabar su espera, cambio de
// zona (builtin 0x40) -> camara clip 1 (-> clip 2 en Llanura); la escena dura lo que suman los clips (a 60 cuadros/s; nieve 420 + 270).
// El conversor deja esos clips como ultimo #ACC de la lista de camaras del objeto 0 (stage.toml `zona_escena` = cuantos); aqui se
// leen del #ZDD cargado, se oculta el marcador y la camara del juego se pisa al empezar el dibujo (AplicarCamaraEscena).
// ---------------------------------------------------------------------------------------------------------------------
// Luchadores quietos mientras dura (como cinematica.cpp): el humano sigue en su mando, que deja de leerse (se inyecta 0); el COM pasa al
// del otro lado (su IA para). X = mgr + 2096 + 8240 * lado, X+5028 = mando (16 bits, -1 = COM).
int16_t g_esc_mando[2] = {-1, -1};
int g_esc_usuario[2] = {-1, -1};
bool g_esc_cambiado[2] = {};

struct Clave { uint32_t f; float v[3]; };
struct Clip {
  uint32_t n = 0;                      // cuadros del clip
  std::vector<Clave> pista[4];         // ojo, objetivo (3 valores), giro, fov (1 valor)
};
struct Escena {
  bool activa = false, cambiada = false;
  uint32_t frame = 0, total = 0;
  bool paso_guest = false;
  uint32_t cuadro_origen = 0;
  uint32_t gestor_ki = 0, ki_inicio[2] = {};
  std::vector<Clip> clips;
  std::vector<uint32_t> inicio;        // cuadro de la escena en que empieza cada clip (el cambio de zona va en inicio[1])
};
Escena g_esc;
std::atomic<bool> g_esc_cam{false};    // hay camara de escena para este cuadro
std::atomic<uint32_t> g_esc_dibujos{0};   // cuadros dibujados desde que empezo (el dibujo es 1 por cuadro; la comprobacion de la pelea es 2 por cuadro, 1 por luchador)
float g_esc_ojo[3], g_esc_obj[3], g_esc_giro = 0, g_esc_fov = 0;

uint8_t* BaseGuest() {
  auto* rt = rex::Runtime::instance();
  return rt ? rt->virtual_membase() : nullptr;
}

float LeeFl(uint32_t a) {
  uint8_t* base = BaseGuest();
  const uint32_t u = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// Sonda existente de pruebas: mide ambos espacios de posicion, no supone que
// el vector de dibujo (+48) y el de simulacion (+64) sean intercambiables.
void MedirEscena(const char* fase) {
  if (!std::getenv("DBZ3_TEST_ESCENA_VOLCADO")) return;
  uint8_t* base = BaseGuest();
  const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
  if (!mgr) return;
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t x = mgr + 2096 + 8240 * k;
    REXLOG_INFO("dbz3 escenarios: medida zona {} cuadro={} guest={} zona={} lado={} "
                "pos=({:.3f},{:.3f},{:.3f}) dibujo=({:.3f},{:.3f},{:.3f}) vida={:.3f} ki={:.3f}",
                fase, g_esc.frame, REX_LOAD_U32(0x8238D6B4), REX_LOAD_U32(kG + 64), k,
                LeeFl(x + 64), LeeFl(x + 68), LeeFl(x + 72),
                LeeFl(x + 48), LeeFl(x + 52), LeeFl(x + 56), LeeFl(x + 6080), LeeFl(x + 6100));
  }
}

// Puntero del #ZDD cargado: el reubicador del juego deja direcciones absolutas; por si quedaran desplazamientos, los < base se suman.
uint32_t Abs(uint32_t base, uint32_t v) { return v < base ? base + v : v; }

void B2AuditarVm();
bool LeerClips(uint32_t cuantos, std::vector<Clip>& out) {
  uint8_t* base = BaseGuest();
  if (!base) return false;
  // Los packs nuevos conservan AMBOS AMC con roles explícitos fuera de la
  // lista del donante. Un pack viejo sigue usando el último ACC, como antes.
  if (g_activa >= kSerie && g_activa < TotalLocal()) {
    const Alta& alta = g_altas[size_t(g_activa - kSerie)];
    if (!alta.transicion_b2.empty() && !g_b2_leido) {
      g_b2_leido = true;
      std::string error;
      if (!b2::Cargar(ModsRoot() / alta.mod / alta.transicion_b2, g_b2, error) ||
          alta.entrada != 5000 + g_b2.grupo) {
        g_b2 = {};
        REXLOG_WARN("dbz3 escenarios [{}]: recurso de transición B2 inválido: {}", alta.mod, error);
      } else {
        REXLOG_INFO("dbz3 escenarios [{}]: B2 grupo {}: {} clips de cámara y {} de trayectoria; guion/raíces/efectos conservados",
                    alta.mod, g_b2.grupo, g_b2.camara.size(), g_b2.trayectoria.size());
        B2AuditarVm();
      }
    }
    if (!g_b2.camara.empty()) {
      if (cuantos > g_b2.camara.size()) return false;
      for (uint32_t i = 0; i < cuantos; ++i) {
        Clip c;
        c.n = g_b2.camara[i].cuadros;
        for (size_t j = 0; j < 4; ++j)
          for (const auto& k : g_b2.camara[i].pistas[j])
            c.pista[j].push_back(Clave{k.cuadro, {k.valor[0], k.valor[1], k.valor[2]}});
        out.push_back(std::move(c));
      }
      return true;
    }
  }
  const uint32_t z = REX_LOAD_U32(kG + 32);
  if (!z) return false;
  const uint32_t ol = Abs(z, REX_LOAD_U32(z + 0x20));
  const uint32_t ob = ol ? Abs(z, REX_LOAD_U32(ol)) : 0;
  const uint32_t n_cam = ob ? REX_LOAD_U32(ob + 0xD4) : 0;
  if (n_cam == 0 || n_cam > 64) return false;
  const uint32_t lst = Abs(z, REX_LOAD_U32(ob + 0xD8));
  const uint32_t acc = Abs(z, REX_LOAD_U32(lst + 4 * (n_cam - 1)));   // el ultimo bloque: el del suceso
  if (std::getenv("DBZ3_TEST_ESCENA_VOLCADO")) {   // diagnostico: estructura del #ZDD cargado
    REXLOG_INFO("dbz3 escenarios: volcado zdd=0x{:08X} lista objetos=0x{:08X} obj0=0x{:08X} n_cam={} lista=0x{:08X}", z, ol, ob, n_cam, lst);
    for (uint32_t k = 0; k < n_cam; ++k) {
      const uint32_t e = REX_LOAD_U32(lst + 4 * k);
      REXLOG_INFO("  cam {} ptr=0x{:08X} -> {:08X} {:08X} {:08X} {:08X} {:08X} {:08X}", k, e, REX_LOAD_U32(Abs(z, e)),
                  REX_LOAD_U32(Abs(z, e) + 4), REX_LOAD_U32(Abs(z, e) + 8), REX_LOAD_U32(Abs(z, e) + 12),
                  REX_LOAD_U32(Abs(z, e) + 16), REX_LOAD_U32(Abs(z, e) + 20));
    }
    for (uint32_t o = 0xC0; o < 0xE8; o += 4) REXLOG_INFO("  obj0+0x{:X} = 0x{:08X}", o, REX_LOAD_U32(ob + o));
  }
  if ((REX_LOAD_U32(acc) & 0xFFFFFFu) != 0x414343u) {   // "#ACC" (el juego lo deja como "!ACC" al reubicarlo)
    REXLOG_WARN("dbz3 escenarios: escena de zona: el ultimo bloque de camaras (0x{:08X}) no es un #ACC", acc);
    return false;
  }
  const uint32_t n_clips = REX_LOAD_U32(acc + 0x10), tab = Abs(acc, REX_LOAD_U32(acc + 0x14));
  if (n_clips < cuantos || n_clips > 64) return false;
  for (uint32_t c = 0; c < cuantos; ++c) {
    Clip clip;
    clip.n = REX_LOAD_U32(tab + 16 * c + 8);
    const uint32_t cl = Abs(acc, REX_LOAD_U32(tab + 16 * c + 12));
    for (uint32_t j = 0; j < 4; ++j) {
      const uint32_t p = Abs(acc, REX_LOAD_U32(cl + 4 * j));
      if (!p) return false;
      const uint32_t nk = REX_LOAD_U32(p + 8), paso = j < 2 ? 16 : 8;
      if (nk == 0 || nk > 20000) return false;
      for (uint32_t k = 0; k < nk; ++k) {
        const uint32_t q = p + 12 + paso * k;
        Clave cv{REX_LOAD_U32(q), {LeeFl(q + 4), j < 2 ? LeeFl(q + 8) : 0.0f, j < 2 ? LeeFl(q + 12) : 0.0f}};
        clip.pista[j].push_back(cv);
      }
    }
    if (clip.n == 0 || clip.n > 5000) return false;
    out.push_back(std::move(clip));
  }
  return true;
}

#include "escenarios_b2_auditoria.inl"

// Valor de una pista en el cuadro f (lineal; fuera de rango = la ultima clave).
void Muestra(const std::vector<Clave>& k, float f, float v[3], int comp) {
  size_t i = 0;
  while (i + 1 < k.size() && float(k[i + 1].f) <= f) ++i;
  const Clave& a = k[i];
  if (i + 1 >= k.size() || f <= float(a.f)) {
    for (int c = 0; c < comp; ++c) v[c] = a.v[c];
    return;
  }
  const Clave& b = k[i + 1];
  const float t = (f - float(a.f)) / float(std::max<uint32_t>(1, b.f - a.f));
  for (int c = 0; c < comp; ++c) v[c] = a.v[c] + (b.v[c] - a.v[c]) * t;
}

// ---------------------------------------------------------------------------------------------------------------------
// DS73: animacion UV por objeto del escenario (#MTA). Traduccion de UvAnim_EvalChannel (EU 0x1BAB60),
// UvAnim_EvalAllChannels (0x1BAD80), UvAnim_CopyStateToGlobals (0x1BAA90) y de los callbacks de escenario
// 0x1DD2D0/0x1DD310/0x1DD3B0/0x1DDD80/0x1E2C60/0x1E2DF0/0x1E2ED0. Ningun numero es inventado: los canales y sus
// claves salen del #MTA (campos_iw.py) y el avance es fRam0049c7dc = 1 por cuadro a 60 Hz.
// ---------------------------------------------------------------------------------------------------------------------

// EU 0x1BAB60 UvAnim_EvalChannel: valor de un descriptor en el cuadro t y avance de los acumuladores u/v.
// El original: si no hay claves o t<0 usa el valor por defecto; si t supera el bucle lo envuelve y suma la parte
// entera; busca la clave y interpola; la ultima clave usa fin de bucle como extremo (l.155043-155114).
float EvalUvCanal(const UvCanal& c, int d, float t) {
  if (d < 0 || d > 5 || c.nk[d] <= 0 || t < 0.0f) return c.defecto[d];
  const int loop = c.bucle[d];
  int ti = int(t);
  float frac = 0.0f;
  if (loop > 0 && loop < ti) {
    ti %= loop;
    frac = t - float(int(t));
  }
  float f = float(ti) + frac;
  const auto& k = c.claves[d];
  const int nk = std::min<int>(c.nk[d], int(k.size()));
  if (nk <= 0) return c.defecto[d];
  int i = 1;
  while (i < nk && !(f < float(k[size_t(i)].f))) ++i;
  const int ia = std::max(0, i - 1);
  const UvClave& a = k[size_t(ia)];
  if (ia == nk - 1) {
    // Original (l.155090-155107): la ultima clave interpola hacia la PRIMERA (piVar6 sigue apuntando al inicio) y
    // usa el fin del bucle como cuadro final.
    const float fin = loop > a.f ? float(loop) : float(a.f + 1);
    const float u = fin > float(a.f) ? (f - float(a.f)) / (fin - float(a.f)) : 0.0f;
    return a.v * (1.0f - u) + k[0].v * u;
  }
  const UvClave& b = k[size_t(ia + 1)];
  const float u = b.f > a.f ? (f - float(a.f)) / float(b.f - a.f) : 0.0f;
  return a.v * (1.0f - u) + b.v * u;
}

// EU 0x1DD310 Task_UvAnimEvalChannels: evalua todos los canales activos del objeto (UvAnim_EvalAllChannels).
// EU 0x1BAD80 UvAnim_EvalAllChannels
void EvaluarCanalesUv(ObjetoUv& o) {
  const uint32_t mascara = o.mascara ? o.mascara : (o.canales.size() >= 16 ? 0xFFFFu : ((1u << o.canales.size()) - 1u));
  for (size_t ch = 0; ch < o.canales.size() && ch < 16; ++ch) {
    if (!(mascara & (1u << ch))) continue;
    const UvCanal& c = o.canales[ch];
    float* s = o.estado[ch];
    for (int d = 0; d < 6; ++d) s[d] = EvalUvCanal(c, d, o.tiempo);
    s[6] += s[4];
    s[7] += s[5];
    s[6] -= float(int(s[6]));
    s[7] -= float(int(s[7]));
  }
}

// EU 0x1DD3B0 Anim_SetUvAnimFlag: marca el objeto como UV animado (escribe 1 en +0xC de la entrada).
void MarcarUvAnim(ObjetoUv& o) { o.flags |= 0x100; }

// EU 0x1DD2D0 Task_UvAnimCopyStateToGlobals: copia la matriz UV (estado 0..3) y los acumuladores u/v (6/7) a los
// registros compartidos del motor (0x4c4f20 y 0x4c4e20/0x4c4e60). En B3 esos registros son del GS de PS2; se
// conservan aqui para que la evaluacion sea completa y para el que pinte el modelo (ver AplicarObjetoUv).
void CopiarEstadoUv(const ObjetoUv& o, float matriz[][4], float u[], float v[]) {
  for (size_t ch = 0; ch < o.canales.size() && ch < 16; ++ch) {
    for (int d = 0; d < 4; ++d) matriz[ch][d] = o.estado[ch][d];
    u[ch] = o.estado[ch][6];
    v[ch] = o.estado[ch][7];
  }
}

// EU 0x1E2DF0 Stage_AnimObjectDraw: deja preparado el dibujo del objeto (copia estado a globales y aplica la
// niebla por flags). El modelo lo pinta el renderizador de B3 porque viaja en el #ZDD del alta; aqui se aplica el
// estado UV a sus ventanas, que es lo unico que cambia lo que se ve.
void AplicarObjetoUv(ObjetoUv& o) {
  if (!o.guest || !o.n) return;
  uint8_t* base = BaseGuest();
  if (!base) return;
  const uint32_t mascara = o.mascara ? o.mascara : (o.canales.size() >= 16 ? 0xFFFFu : ((1u << o.canales.size()) - 1u));
  for (size_t ch = 0; ch < o.canales.size() && ch < 16; ++ch) {
    if (!(mascara & (1u << ch))) continue;
    // El estado UV es absoluto (se recalcula del modelo base al dibujar); las ventanas del guest ya llevan el delta
    // anterior, asi que se escribe la diferencia.
    const float du = o.estado[ch][6] - o.aplicado_u[ch], dv = o.estado[ch][7] - o.aplicado_v[ch];
    o.aplicado_u[ch] = o.estado[ch][6];
    o.aplicado_v[ch] = o.estado[ch][7];
    if (du == 0.0f && dv == 0.0f) continue;
    for (uint32_t i = 0; i < o.n; ++i) {
      const uint32_t q = o.guest + 44 * i + 36;
      float u, v;
      uint32_t b0 = REX_LOAD_U32(q), b1 = REX_LOAD_U32(q + 4);
      std::memcpy(&u, &b0, 4);
      std::memcpy(&v, &b1, 4);
      u += du;
      v += dv;
      std::memcpy(&b0, &u, 4);
      std::memcpy(&b1, &v, 4);
      REX_STORE_U32(q, b0);
      REX_STORE_U32(q + 4, b1);
    }
  }
}

// EU 0x1E2C60 Stage_AnimObjectUpdateUVScroll: avanza el tiempo del objeto, evalua sus canales y aplica la deriva a
// las ventanas del modelo. Despues el original llama a Anim_StepMaterialAnim / Anim_StepModelAnim / Anim_StepUvAnim
// (las tres funciones del nodo): las dos primeras las lleva PasoCapas con los datos del stage.toml y la tercera es
// este mismo estado.
void ActualizarObjetoUv(ObjetoUv& o, float dt) {
  o.tiempo += 60.0f * dt;   // Stage_UpdateObjAnims l.394132: + fRam0049c7dc (1 a 60 Hz, como PasoCapas)
  EvaluarCanalesUv(o);
  AplicarObjetoUv(o);
}

// EU 0x1E2ED0 Stage_CreateAnimUVObject: crea el objeto animado de la entrada (0,1) del escenario con sus canales
// #MTA. Los canales salen de la lista de la variante (0x44ABE0): los IDs >=100 son objetos UV (objeto = ID-100).
// Aqui los trae stage.toml (`uvobjeto`/`uvcanal`, campos_iw.py) porque esa tabla vive en el ELF.
void CrearObjetoUv(Alta& a, const std::string& v) {
  ObjetoUv o;
  int entrada = 1;
  unsigned mascara = 0;
  unsigned n = 0;
  char hex[600] = {};
  const int campos = std::sscanf(v.c_str(), "%d,%u,%u,%599[0-9A-Fa-f]", &entrada, &mascara, &n, hex);
  if (campos < 2) return;
  o.entrada = entrada;
  o.mascara = mascara & 0xFFFFu;
  o.n = n;
  if (campos >= 4 && hex[0]) {
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
      const char b2[3] = {hex[i], hex[i + 1], 0};
      o.firma.push_back(uint8_t(std::strtoul(b2, nullptr, 16)));
    }
  }
  MarcarUvAnim(o);
  a.uvobjetos.push_back(std::move(o));
}

// `uvcanal = "<canal>;<n>,<bucle>,<defecto>,<cuadro=valor|...>;... (6 descriptores)"`. Se anade al ultimo
// `uvobjeto`; los descriptores que falten quedan sin claves (valor por defecto 0).
void AnadirCanalUv(Alta& a, const std::string& v) {
  if (a.uvobjetos.empty()) return;
  ObjetoUv& o = a.uvobjetos.back();
  const size_t sc = v.find(';');
  const int ch = std::atoi(v.substr(0, sc).c_str());
  if (ch < 0 || ch >= 16) return;
  if (size_t(ch) >= o.canales.size()) o.canales.resize(size_t(ch) + 1);
  UvCanal& c = o.canales[size_t(ch)];
  size_t ini = sc == std::string::npos ? v.size() : sc + 1;
  int d = 0;
  while (ini < v.size() && d < 6) {
    size_t fin = v.find(';', ini);
    if (fin == std::string::npos) fin = v.size();
    const std::string desc = v.substr(ini, fin - ini);
    unsigned nk = 0, bucle = 0;
    float defecto = 0.0f;
    int usado = 0;
    const int leidos = std::sscanf(desc.c_str(), "%u,%u,%f%n", &nk, &bucle, &defecto, &usado);
    if (leidos >= 3) {
      c.nk[d] = int(nk);
      c.bucle[d] = int(bucle);
      c.defecto[d] = defecto;
      if (usado > 0) {
        size_t p = size_t(usado);
        while (p < desc.size() && desc[p] == ',') ++p;
        while (p < desc.size() && c.claves[d].size() < nk) {
          size_t pe = desc.find('|', p);
          if (pe == std::string::npos) pe = desc.size();
          const std::string kv = desc.substr(p, pe - p);
          const size_t eq = kv.find('=');
          if (eq != std::string::npos)
            c.claves[d].push_back(UvClave{int32_t(std::strtol(kv.substr(0, eq).c_str(), nullptr, 10)),
                                          std::strtof(kv.substr(eq + 1).c_str(), nullptr)});
          p = pe + 1;
        }
      }
    }
    ini = fin + 1;
    ++d;
  }
}

// EU 0x1DDD80 Task_RunUpdateCallbacksFlag2800: recorre los objetos del alta y llama a su update solo si llevan los
// bits 0x2800 (el original omite los demas en este pase). El objeto UV de Stage_CreateAnimUVObject lleva 0x100 y por
// tanto no entra; los que si lo declaren en stage.toml (`uvobjeto` con flags 0x2800) se actualizan aqui.
void PasarCallbacks2800(Alta& a, float dt) {
  for (ObjetoUv& o : a.uvobjetos)
    if ((o.flags & 0x2800) == 0x2800) ActualizarObjetoUv(o, dt);
}

// El cambio de zona del propio motor (sub_820CC6C0: suceso + G+0x40 ^= 1 + luz y niebla); pasa por el gancho que lo bloquea en las altas.
void CambiarZonaMotor(PPCContext& ctx, uint8_t* base) {
  PPCContext c = ctx;
  g_zona_motor = true;
  DBZ3_CALL_EU(sub_820CC6C0)(c, base);
  g_zona_motor = false;
  dbz3::clima::EscenarioPedido(true);
}

void SoltarLuchadores() {
  uint8_t* base = BaseGuest();
  const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t x = mgr + 2096 + 8240 * k;
    if (mgr && g_esc_cambiado[k] && int16_t(REX_LOAD_U16(x + 5028)) == g_esc_usuario[k])
      REX_STORE_U16(x + 5028, uint16_t(g_esc_mando[k]));
    if (g_esc_usuario[k] >= 0) dbz3::net::InyectarPad(uint32_t(g_esc_usuario[k]), -1);
    g_esc_cambiado[k] = false;
    g_esc_usuario[k] = -1;
  }
}

void QuietarLuchadores() {
  uint8_t* base = BaseGuest();
  const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
  if (!mgr) return;
  for (uint32_t k = 0; k < 2; ++k) g_esc_mando[k] = int16_t(REX_LOAD_U16(mgr + 2096 + 8240 * k + 5028));
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t x = mgr + 2096 + 8240 * k;
    const int16_t otro = g_esc_mando[1 - k];
    g_esc_cambiado[k] = g_esc_mando[k] < 0 || g_esc_mando[k] > 3;
    const int u = g_esc_cambiado[k] ? (otro >= 0 && otro <= 3 ? otro : 0) : g_esc_mando[k];
    g_esc_usuario[k] = u;
    dbz3::net::InyectarPad(uint32_t(u), 0);
    if (g_esc_cambiado[k]) REX_STORE_U16(x + 5028, uint16_t(u));
  }
}

// solESC2: anular entradas no detiene la actualizacion de ki de B3. Conservar
// los bits originales solo durante el candidato de nieve; nunca escribir en
// otro gestor ni despues de salir de la pelea. No simula el guion B2 pendiente.
void ConservarKiEscena() {
  uint8_t* base = BaseGuest();
  if (!base || !g_esc.gestor_ki || REX_LOAD_U32(kMgrPtr) != g_esc.gestor_ki ||
      REX_LOAD_U32(g_esc.gestor_ki + kEstadoCombate) != 4) return;
  for (uint32_t k = 0; k < 2; ++k)
    REX_STORE_U32(g_esc.gestor_ki + 2096 + 8240 * k + 6100, g_esc.ki_inicio[k]);
}

void TerminarEscena(const char* por) {
  if (!g_esc.activa) return;
  ConservarKiEscena();
  MedirEscena(por);
  g_esc.activa = false;
  g_esc_cam = false;
  SoltarLuchadores();
  dbz3::combate::OcultarHud(false);
  REXLOG_INFO("dbz3 escenarios: escena de zona {} en el cuadro {} de {} (zona cambiada: {})", por, g_esc.frame, g_esc.total,
              g_esc.cambiada);
  g_esc.clips.clear();
}

#include "escenarios_b2_motor.inl"

bool EmpezarEscena(uint32_t cuantos) {
  Escena e;
  if (!LeerClips(cuantos, e.clips)) return false;
  uint8_t* base = BaseGuest();
  e.paso_guest = REXCVAR_GET(dbz3_escenarios_zona_paso_guest) && g_activa >= kSerie &&
                 g_altas[size_t(g_activa - kSerie)].entrada == 5007;
  e.cuadro_origen = REX_LOAD_U32(0x8238D6B4);  // contador del bucle guest (sub_820921E0)
  if (e.paso_guest) {
    e.gestor_ki = REX_LOAD_U32(kMgrPtr);
    if (e.gestor_ki)
      for (uint32_t k = 0; k < 2; ++k)
        e.ki_inicio[k] = REX_LOAD_U32(e.gestor_ki + 2096 + 8240 * k + 6100);
  }
  uint32_t t = 0;
  for (const Clip& c : e.clips) {
    e.inicio.push_back(t);
    t += c.n;
  }
  e.total = t;
  e.activa = true;
  g_esc = std::move(e);
  g_esc_dibujos = 0;
  QuietarLuchadores();
  dbz3::combate::OcultarHud(true);
  MedirEscena("inicio");
  std::string d;
  for (const Clip& c : g_esc.clips) d += " " + std::to_string(c.n);
  REXLOG_INFO("dbz3 escenarios: escena de zona: empieza ({} clips de camara:{} cuadros; {:.1f} s)", g_esc.clips.size(), d,
              double(g_esc.total) / 60.0);
  return true;
}

// Cada comprobacion de la pelea (ComprobarZonaB, 2 por cuadro medido: una por luchador): el cuadro de la escena es el del dibujo;
// el cambio de zona va al empezar el clip 1.
void TickEscena(PPCContext& ctx, uint8_t* base) {
  if (!g_esc.activa) return;
  const uint32_t mgr = REX_LOAD_U32(kMgrPtr);
  if (!mgr || REX_LOAD_U32(mgr + kEstadoCombate) != 4) {   // la pelea acabo o se salio
    TerminarEscena("cortada");
    return;
  }
  g_esc.frame = g_esc.paso_guest ? REX_LOAD_U32(0x8238D6B4) - g_esc.cuadro_origen : g_esc_dibujos.load();
  ConservarKiEscena();
  if (g_esc.frame >= g_esc.total) {
    TerminarEscena("terminada");
    return;
  }
  if (!g_esc.cambiada && g_esc.frame >= g_esc.inicio[1]) {
    g_esc.cambiada = true;
    CambiarZonaMotor(ctx, base);
    ConservarKiEscena();
    MedirEscena("cambio");
    REXLOG_INFO("dbz3 escenarios: escena de zona: cambio de zona del motor en el cuadro {} (G+64={})", g_esc.frame,
                REX_LOAD_U32(kG + 64));
  }
  size_t i = g_esc.clips.size() - 1;
  while (i > 0 && g_esc.frame < g_esc.inicio[i]) --i;
  const Clip& c = g_esc.clips[i];
  const float f = float(g_esc.frame - g_esc.inicio[i]);
  float ojo[3], obj[3], giro[3] = {}, fov[3] = {};
  Muestra(c.pista[0], f, ojo, 3);
  Muestra(c.pista[1], f, obj, 3);
  Muestra(c.pista[2], f, giro, 1);
  Muestra(c.pista[3], f, fov, 1);
  std::memcpy(g_esc_ojo, ojo, sizeof(ojo));
  std::memcpy(g_esc_obj, obj, sizeof(obj));
  g_esc_giro = giro[0];
  g_esc_fov = fov[0];
  g_esc_cam = true;
  static int nlog = -1;
  static const bool cam_log = std::getenv("DBZ3_TEST_ESCENA_VOLCADO") != nullptr;   // DS189: traza solo en pruebas
  if (cam_log && g_esc.frame % 60 == 0 && nlog != int(g_esc.frame))
    REXLOG_INFO("dbz3 escenarios: escena de zona cuadro {} clip {}/{} ojo ({:.1f} {:.1f} {:.1f}) obj ({:.1f} {:.1f} {:.1f}) fov {:.2f}",
                g_esc.frame, i, g_esc.clips.size(), ojo[0], ojo[1], ojo[2], obj[0], obj[1], obj[2], fov[0]);
  nlog = int(g_esc.frame);
}

// Ring out con zona B (dbz3_escenarios_zonas_b): el alta cargada tiene zona B -> se recarga el escenario
// del combate con el bin de la zona B (su objeto 0 es la otra zona; las camaras de su objeto 0 son las de
// la transicion de B2). Devuelve true si ha hecho el cambio (el llamador consume el aviso de ring out).
bool PasarZonaB(PPCContext& ctx, uint8_t* base) {
  // X1esc 23/10: el cambio de zona es el del propio motor (sub_820CC6C0: suceso + G+0x40 ^= 1 + regenera luz y niebla).
  // Los bins convertidos de B2 de los grupos 0, 4, 7 y 8 ya traen la zona B como objeto 1 del #ZDD (n_obj = 2). La
  // recarga entera del escenario (sub_820C26E0) que se probaba antes dejaba el objeto +16 a cero y cerraba el juego
  // (lr 0x820BD300, sub_820BE2E8).
  if (g_activa < kSerie || size_t(g_activa - kSerie) >= g_altas.size()) return false;
  const int entrada = g_altas[size_t(g_activa - kSerie)].entrada;
  // Ronda nocturna: los cortes heredados no equivalen a escenas aceptadas.
  // La máquina común de laboratorio no depende del aviso de ring out.
  if (entrada == 5000 || entrada == 5002 || entrada == 5004 || entrada == 5007 || entrada == 5008) {
    if (dbz3::net::Session::Get().active() || !std::getenv("DBZ3_TEST_B2_LEGACY")) return false;
    if (entrada != 5007 && !REXCVAR_GET(dbz3_escenarios_b2_tres_provisional)) return false;
  }
  // Base: el conversor viejo eliminaba raices y cambiaba los indices de hueso
  // de la zona B (r3=0x290 -> lectura0x294). Desde v18 conserva TODAS las raices;
  // una copia antigua duplicada puede seguir sirviendo el bin viejo (UH_final).
  if (entrada == 5000 && !REXCVAR_GET(dbz3_escenarios_base_zona_b)) return false;
  const uint32_t zdd = REX_LOAD_U32(kG + 32);
  if (!zdd || REX_LOAD_U32(zdd + 4) < 2 || REX_LOAD_U32(kG + 64) != 0) {   // sin zona B o ya en ella
    static std::atomic<int> nn{0};
    if (nn.fetch_add(1) < 3)
      REXLOG_INFO("dbz3 escenarios: sin cambio de zona: zdd=0x{:08X} n_obj={} G+64={}", zdd, zdd ? REX_LOAD_U32(zdd + 4) : 0, REX_LOAD_U32(kG + 64));
    return false;
  }
  if (g_esc.activa) return true;   // la escena ya esta en marcha: el aviso se consume sin hacer nada
  const uint32_t n_escena = g_altas[size_t(g_activa - kSerie)].escena;
  // Online no: el cambio de zona iria al cuadro de DIBUJO de cada PC y los dos se desincronizarian (corte directo, como antes).
  if (n_escena >= 2 && REXCVAR_GET(dbz3_escenarios_zona_escena) && !dbz3::net::Session::Get().active() && EmpezarEscena(n_escena)) {
    REXLOG_INFO("dbz3 escenarios: ring out (aviso {}): escena de cambio de zona (alta {})",
                REX_LOAD_U8(REX_LOAD_U32(kMgrPtr) + kAvisoRing), g_activa);
    return true;
  }
  CambiarZonaMotor(ctx, base);
  REXLOG_INFO("dbz3 escenarios: ring out (aviso {}): cambio de zona del motor (alta {}, zona B = objeto 1)",
              REX_LOAD_U8(REX_LOAD_U32(kMgrPtr) + kAvisoRing), g_activa);
  return true;
}

}  // namespace

bool ConsumirLanzamientoB2AntesDeReaccion(PPCContext& ctx,uint8_t* base) {
  return B2ConsumirAntesDeReaccion(ctx,base);
}

int Total() { return kSerie + int(g_publicas); }
int Visibles() { return int(g_visibles); }
int Posicion() { return g_pos_sel.load(); }
int Cuantos() { return g_cuantos.load(); }
int RegistroSelector() { return g_reg_sel.load(); }
std::string Origen(int registro) {
  if (registro >= 0 && registro < kSerie) return "B3";
  if (registro >= kSerie && registro - kSerie < int(g_altas.size())) return g_altas[size_t(registro - kSerie)].origen;
  return {};
}

bool AltaActiva() { return g_activa >= 0; }

// CAM-INICIO 5/12: camara de presentacion propia de cada alta. Los altas usan los 3 clips #ACC del donante 44 (encuadres pensados para
// su mapa); tools/cam_inicio.py genera `cam_inicio.bin` en la carpeta del mod con los MISMOS cuadros y claves y valores nuevos
// ("CAMI", n, n f32 LE: clip -> pista -> clave -> valores). Aqui se escriben sobre el primer #ACC del objeto 0 ya cargado. Solo altas.
static bool g_ci_hecho = false;
void CamInicioReiniciar() { g_ci_hecho = false; }
void CamInicioAplicar() {
  if (g_ci_hecho || !REXCVAR_GET(dbz3_escenarios_cam_inicio)) return;
  if (g_activa < kSerie || size_t(g_activa - kSerie) >= g_altas.size()) return;
  uint8_t* base = BaseGuest();
  if (!base) return;
  const uint32_t z = REX_LOAD_U32(kG + 32);
  if (!z) return;
  const uint32_t ol = Abs(z, REX_LOAD_U32(z + 0x20));
  const uint32_t ob = ol ? Abs(z, REX_LOAD_U32(ol)) : 0;
  const uint32_t n_cam = ob ? REX_LOAD_U32(ob + 0xD4) : 0;
  if (n_cam == 0 || n_cam > 64) return;
  const uint32_t acc = Abs(z, REX_LOAD_U32(Abs(z, REX_LOAD_U32(ob + 0xD8))));   // el primer bloque: la presentacion
  if ((REX_LOAD_U32(acc) & 0xFFFFFFu) != 0x414343u) return;                      // "#ACC" / "!ACC"
  g_ci_hecho = true;                                                             // un intento por carga
  const Alta& alta = g_altas[size_t(g_activa - kSerie)];
  std::ifstream f(ModsRoot() / alta.mod / "cam_inicio.bin", std::ios::binary);
  char cab[8];
  if (!f.read(cab, 8) || std::memcmp(cab, "CAMI", 4) != 0) return;               // sin fichero: camara del donante
  uint32_t n = 0;
  std::memcpy(&n, cab + 4, 4);
  if (n == 0 || n > 200000) return;
  std::vector<float> v(n);
  if (!f.read(reinterpret_cast<char*>(v.data()), std::streamsize(n) * 4)) return;
  const uint32_t n_clips = REX_LOAD_U32(acc + 0x10), tab = Abs(acc, REX_LOAD_U32(acc + 0x14));
  if (n_clips == 0 || n_clips > 64) return;
  std::vector<uint32_t> dir;                                                      // direcciones de los valores, en el orden del fichero
  for (uint32_t c = 0; c < n_clips; ++c) {
    const uint32_t cl = Abs(acc, REX_LOAD_U32(tab + 16 * c + 12));
    for (uint32_t j = 0; j < 4; ++j) {
      const uint32_t p = Abs(acc, REX_LOAD_U32(cl + 4 * j));
      const uint32_t nk = p ? REX_LOAD_U32(p + 8) : 0, comp = j < 2 ? 3 : 1;
      if (nk == 0 || nk > 20000) return;
      for (uint32_t k = 0; k < nk; ++k)
        for (uint32_t m = 0; m < comp; ++m) dir.push_back(p + 12 + (j < 2 ? 16 : 8) * k + 4 + 4 * m);
    }
  }
  if (dir.size() != n) {
    REXLOG_WARN("dbz3 escenarios [{}]: cam_inicio.bin no encaja con el #ACC cargado ({} valores frente a {}): camara del donante", alta.mod,
                n, dir.size());
    return;
  }
  for (uint32_t i = 0; i < n; ++i) {
    if (!std::isfinite(v[i])) return;
  }
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t u;
    std::memcpy(&u, &v[i], 4);
    REX_STORE_U32(dir[i], u);
  }
  REXLOG_INFO("dbz3 escenarios [{}]: camara de presentacion propia aplicada ({} valores, {} clips)", alta.mod, n, n_clips);
}

std::atomic<int64_t> g_selector_visto{0};   // ms (steady_clock) del ultimo fotograma del selector (lo usa AzarTodos)
std::atomic<bool> g_selector_activo{false};  // false al confirmar escenario o perder dtar: oculta la barra al instante
bool SelectorVisible() {
  return g_selector_activo.load() &&
         std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() -
             g_selector_visto.load() < 400;
}

int PorMod(const std::string& mod) {
  for (size_t i = 0; i < g_publicas; ++i)
    if (g_altas[i].mod == mod) return kSerie + int(i);
  return -1;
}

int CampoIW(int campo) { return PorMod("Campo IW " + std::to_string(campo)); }   // altas de mod center hd/campos_iw.py

void OcultarFondo(bool ocultar) {
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  if (!base) return;
  constexpr uint32_t kFondo = 0x4C;   // G+0x4C bit0: sub_820C1E98 lo lee; sub_820C1E68/1E80 lo ponen/quitan
  const uint32_t v = REX_LOAD_U32(kG + kFondo);
  if (ocultar) {
    if (g_fondo < 0) g_fondo = int(v & 1u);
    if (v & 1u) {
      REX_STORE_U32(kG + kFondo, v & ~1u);
      REXLOG_INFO("dbz3 escenarios: fondo del escenario apagado (G+0x4C=0x{:08X})", v & ~1u);
    }
  } else if (g_fondo >= 0) {
    const uint32_t w = (v & ~1u) | uint32_t(g_fondo);
    REX_STORE_U32(kG + kFondo, w);
    REXLOG_INFO("dbz3 escenarios: fondo del escenario restaurado (G+0x4C=0x{:08X})", w);
    g_fondo = -1;
  }
}

// Nombres oficiales: los rotulos del selector (data_<idioma>.afs 2043, textura 0, una fila por casilla),
// copiados a texto. Fila de cada registro: las variantes (ISLAND B, TOWN B, NAMEC B, KAIOU B y EARTH, que
// usa el mapa de ROCK) llevan el nombre de su mapa.
std::string Nombre(int registro, int idioma) {
  static const char* const kFilas[12][5] = {   // ingles, aleman, frances, espanol, italiano
      {"Red Ribbon Base", "Red Ribbon Basis", "Base Ruban rouge", "Base de la Red Ribbon", "Base Red Ribbon"},
      {"Grandpa Gohan's House", "Großvaters Haus", "Chez Grand-père", "Casa del abuelo", "Casa del nonno"},
      {"Inside Buu", "In Buu", "Entrailles de Buu", "Dentro de Bu", "Dentro Bu"},
      {"Archipelago", "Archipel", "Archipel", "Archipiélago", "Arcipelago"},
      {"Supreme Kai's World", "Kaioshins Welt", "Monde de Kaïo Shin", "Mundo de Kaiyoshin", "Mondo di Kaiohshin"},
      {"Hyperbolic Time Chamber", "Raum v. Geist/Zeit", "Salle Esprit / Temps", "Cámara de Tiempo Hiperbólico",
       "Stanza Tempo e Spirito"},
      {"Planet Namek", "Planet Namek", "Planète Namek", "Planeta Namek", "Pianeta Namek"},
      {"Mountains", "Felsenberg", "Montagnes rocheuses", "Montañas rocosas", "Montagna rocciosa"},
      {"World Tournament Stage", "Stufe Welt-Kampf", "Niveau Champ. du Monde", "Escenario de Torneo Mundial",
       "Livello Torneo mondiale"},
      {"Urban Area", "Stadt", "Zone urbaine", "Zona urbana", "Città"},
      {"Plains", "Ebenen", "Plaines", "Llanuras", "Pianure"},
      {"Cell Ring", "Cell-Ring", "Anneau de Cell", "Ring de Cell", "Ring di Cell"},
  };
  // BUDO, MIND&TIME, ISLAND, TOWN, ROCK, PLANE, GOKU, NAMEC, CELL, KAIOU, BUU BODY, ISLAND B, TOWN B, EARTH,
  // NAMEC B, KAIOU B, R&R BASE
  static const int kFila[kSerie] = {8, 5, 3, 9, 7, 10, 1, 6, 11, 4, 2, 3, 9, 7, 6, 4, 0};
  if (registro >= kSerie && registro < TotalLocal()) {
    const Alta& a = g_altas[size_t(registro - kSerie)];
    const int c = ColumnaIdioma(idioma);
    if (c >= 0 && !a.titulos[size_t(c)].empty()) return a.titulos[size_t(c)];
    return a.titulo.empty() ? a.mod : a.titulo;
  }
  if (registro < 0 || registro >= kSerie) return {};
  static const char* const kPtJa[12][2] = {
      {"Base da Red Ribbon", "レッドリボン軍基地"},
      {"Casa do vovô Gohan", "孫悟飯じいちゃんの家"},
      {"Dentro de Buu", "ブウの体内"},
      {"Arquipélago", "群島"},
      {"Mundo do Supremo Senhor Kaioh", "界王神界"},
      {"Sala do Tempo", "精神と時の部屋"},
      {"Planeta Namekusei", "ナメック星"},
      {"Montanhas rochosas", "岩山"},
      {"Arena do Torneio Mundial", "天下一武道会会場"},
      {"Área urbana", "都市"},
      {"Planícies", "平原"},
      {"Arena de Cell", "セルリング"},
  };
  if (idioma == 9 || idioma == 2)
    return kPtJa[kFila[registro]][idioma == 9 ? 0 : 1];
  const int col = idioma == 3 ? 1 : idioma == 4 ? 2 : idioma == 5 ? 3 : idioma == 6 ? 4 : 0;   // 1, 2: ingles
  return kFilas[kFila[registro]][col];
}

std::string Nombre(int registro) { return Nombre(registro, dbz3::settings::UiLanguage()); }

static std::vector<Alta> LeerAltas(bool arranque) {
  std::vector<Alta> altas;
  std::error_code ec;
  for (const auto& info : ListMods(false)) {
    if (!info.enabled) continue;
    const auto file = ModsRoot() / std::filesystem::u8path(info.name) / "stage.toml";
    if (!std::filesystem::is_regular_file(file, ec)) continue;
    std::ifstream in(file);
    if (in.peek() == 0xEF) {
      char bom[3]{};
      in.read(bom,3);
      if (std::memcmp(bom,"\xEF\xBB\xBF",3)) { in.clear(); in.seekg(0); }
    }
    const auto inicio = altas.size();
    bool parche = false;
    std::string line;
    Alta* a = nullptr;
    while (std::getline(in, line)) {
      line = Limpia(line);
      if (line.empty() || line.front() == '#') continue;
      if (line.front() == '[') {
        a = nullptr;
        if (line == "[[escenario]]" || line == "[escenario]") a = &altas.emplace_back(Alta{info.name});
        else if (line.find("parche") != std::string::npos) parche = true;
        continue;
      }
      const auto eq = line.find('=');
      if (!a || eq == std::string::npos) continue;
      const std::string k = Limpia(line.substr(0, eq)), v = Valor(line.substr(eq + 1));
      if (k == "nombre") a->nombre = v.substr(0, 15);
      else if (k == "titulo" || k == "titulo_en") a->titulo = v;
      else if (auto it = std::find(std::begin(kTituloIdioma), std::end(kTituloIdioma), k); it != std::end(kTituloIdioma))
        a->titulos[size_t(it - std::begin(kTituloIdioma))] = v;
      else if (k == "entrada") a->entrada = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      else if (k == "id_se") a->id_se = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      else if (k == "tema") a->tema = std::atoi(v.c_str());
      else if (k == "menu") a->menu = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      else if (k == "variante") a->variante = std::atoi(v.c_str());   // 12b: registro del Circle
      else if (k == "musica") a->musica = int(std::strtoul(v.c_str(), nullptr, 10));   // 12c: entrada ADX
      else if (k == "zona_escena") a->escena = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      else if (k == "transicion_b2") {
        // El conversor usa un nombre fijo dentro del propio mod.
        if (v == "transicion_b2.b2t") a->transicion_b2 = v;
      }
      else if (k == "zona_b") a->zona_b = uint32_t(std::strtoul(v.c_str(), nullptr, 10));
      else if (k == "selector") a->oculta = v == "false" || v == "no" || v == "0";
      else if (k == "nubes") {
        Nube nb;
        char hex[600] = {};
        const int campos = std::sscanf(v.c_str(), "%599[0-9A-Fa-f],%u,%f,%f,%u,%f,%f,%d,%d", hex, &nb.n, &nb.du, &nb.dv,
                                       &nb.tam, &nb.px, &nb.py, &nb.capa, &nb.sigue);
        if (campos < 5)
          std::sscanf(v.c_str(), "%599[0-9A-Fa-f],%u,%f,%f,%u", hex, &nb.n, &nb.du, &nb.dv, &nb.tam);
        if (nb.n > 0 && nb.tam > 0) {
          for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
            const char b2[3] = {hex[i], hex[i + 1], 0};
            nb.firma.push_back(uint8_t(std::strtoul(b2, nullptr, 16)));
          }
          if (nb.firma.size() >= 16) a->nubes.push_back(std::move(nb));
        }
      }
      else if (k == "arrastre") a->arrastre = !(v == "false" || v == "no" || v == "0");
      else if (k == "capas") {
        a->capa_flags = 0;
        std::sscanf(v.c_str(), "%u,%f,%f", &a->capa_flags, &a->capa_ex, &a->capa_ey);
      }
      else if (k == "capa") {
        int L = -1;
        Capa c;
        if (std::sscanf(v.c_str(), "%d,%f,%f,%f,%f", &L, &c.u, &c.v, &c.px, &c.py) == 5 && L >= 0 && L < 8) {
          if (a->capas.empty()) a->capas.resize(8);
          c.acc_u = c.acc_v = 0;
          a->capas[size_t(L)] = c;
        }
      }
      else if (k == "dinamico") {
        Dinamico d;
        char nom[64] = {};
        if (std::sscanf(v.c_str(), "%d,%d,%f,%f,%f,%63[^\n]", &d.modelo, &d.rejilla, &d.x, &d.y, &d.z, nom) == 6) {
          d.nombre = nom;
          a->dinamicos.push_back(std::move(d));
        }
      }
      else if (k == "uvanim") a->uvanim = v;
      else if (k == "uvobjeto") CrearObjetoUv(*a, v);   // DS73: objeto UV animado del escenario (#MTA)
      else if (k == "uvcanal") AnadirCanalUv(*a, v);
      else if (k == "variante_escena") a->variante_escena = std::atoi(v.c_str());   // DS73: iRam004db2c0
      else if (k == "setup") a->setup = v;   // DS63: funcion de montaje del original (informativa)
      else if (k == "clima" || k == "polvo" || k == "particulas") {
        // DS63: "tipo,n,tam,vel,area,alto,RRGGBB,viento[,afs,hijo_amt,tex]"
        ClimaP c;
        char tipo[32] = {};
        if (std::sscanf(v.c_str(), "%31[^,],%u,%f,%f,%f,%f,%x,%f,%u,%u,%u", tipo, &c.n, &c.tam, &c.vel, &c.area,
                        &c.alto, &c.color, &c.viento, &c.afs, &c.hijo_amt, &c.tex) >= 7) {
          c.tipo = tipo;
          if (k == "polvo" || c.tipo.empty()) c.tipo = "dust";
          c.color &= 0xFFFFFFu;
          if (c.n > 0 && c.n <= 4000) a->climas.push_back(std::move(c));
        }
      }
      else if (k == "destello") {
        // DS63: "x,y,z,tam,RRGGBB[,afs,hijo_amt,tex]" (s_LensFlare 0x1DE690)
        DestelloP d;
        if (std::sscanf(v.c_str(), "%f,%f,%f,%f,%x,%u,%u,%u", &d.x, &d.y, &d.z, &d.tam, &d.color, &d.afs,
                        &d.hijo_amt, &d.tex) >= 5) {
          d.color &= 0xFFFFFFu;
          a->destellos.push_back(std::move(d));
        }
      }
      else if (k == "mosaico") {
        // DS63: "paso,afs,amb_hijo,amo,amt,variante" (Stage_DrawTiledGround 0x1E2590). amb_hijo = 0xFFFFFFFF
        // cuando amo/amt son entradas sueltas del AFS.
        MosaicoP m;
        char amb[32] = {};
        if (std::sscanf(v.c_str(), "%f,%u,%31[^,],%u,%u,%d", &m.paso, &m.afs, amb, &m.amo, &m.amt, &m.variante) == 6) {
          m.amb_hijo = (amb[0] == '-' || std::strcmp(amb, "0xFFFFFFFF") == 0) ? 0xFFFFFFFFu
                                                                              : uint32_t(std::strtoul(amb, nullptr, 10));
          m.on = m.paso > 1.0f && m.afs != 0 && m.amt != 0;
          if (m.on) a->mosaico = m;
        }
      }
      else if (k == "material") {   // "firma hex,cuadros del bucle" (EU 0x1DD590)
        Material m;
        char hex[600] = {};
        if (std::sscanf(v.c_str(), "%599[0-9A-Fa-f],%u", hex, &m.frames) == 2 && m.frames > 0) {
          for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
            const char b2[3] = {hex[i], hex[i + 1], 0};
            m.firma.push_back(uint8_t(std::strtoul(b2, nullptr, 16)));
          }
          if (m.firma.size() >= 12) a->mats.push_back(std::move(m));
        }
      }
      else if (k == "matclave") {   // "firma hex,cuadro,RRGGBBAA"
        char hex[600] = {};
        unsigned f = 0, rgba = 0;
        if (std::sscanf(v.c_str(), "%599[0-9A-Fa-f],%u,%x", hex, &f, &rgba) == 3) {
          std::vector<uint8_t> firma;
          for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
            const char b2[3] = {hex[i], hex[i + 1], 0};
            firma.push_back(uint8_t(std::strtoul(b2, nullptr, 16)));
          }
          for (Material& m : a->mats)
            if (m.firma == firma) m.claves.push_back(MatClave{f, rgba});
        }
      }
      else if (k == "niebla") {   // "RRGGBB,ini,fin[,fogA,fogB]" (24 bits de color)
        // Compatibilidad con los stage.toml viejos ("RRGGBBAA"): el color bueno son los 6 primeros digitos.
        const size_t coma = v.find(',');
        const std::string tok = coma == std::string::npos ? v : v.substr(0, coma);
        unsigned col = 0;
        if (tok.size() >= 8) col = unsigned(std::strtoul(tok.substr(0, 6).c_str(), nullptr, 16));
        else col = unsigned(std::strtoul(tok.c_str(), nullptr, 16));
        a->niebla_color = col & 0xFFFFFFu;
        a->niebla = coma != std::string::npos;
        if (coma != std::string::npos) {
          const int campos = std::sscanf(v.c_str() + coma + 1, "%f,%f,%f,%f", &a->niebla_ini, &a->niebla_fin,
                                         &a->niebla_a, &a->niebla_b);
          a->niebla = campos >= 2;
          a->niebla_extra = campos == 4;
        }
      }
    }
    if (!parche && altas.size() == inicio) altas.emplace_back(Alta{info.name});
  }
  // Campos de IW (campos_iw.py): antes se ocultaban todos (el carrusel de 24 no daba para mas). ESC-JUGABLES 12/11: la rueda
  // ya gira sin fin, asi que salen los que se juegan bien (medidos); los que no (interior de la nave, campos en vuelo
  // sobre agua/nubes) estan en res/datos/escenarios_no_jugables.toml. Los minijuegos los buscan por carpeta (CampoIW).
  // Origen (peticion a, 8/11): el juego de la ISO de origen.txt (lo escribe tools/escenarios_convertir.py); si no hay, "Mod".
  for (auto& a : altas) {
    std::ifstream o(ModsRoot() / std::filesystem::u8path(a.mod) / "origen.txt");
    std::string iso;
    std::getline(o, iso, '|');
    a.origen = iso.find("Infinite") != std::string::npos ? "IW"
               : iso.find("Shin Budokai") != std::string::npos ? "SB"
               : iso.find("Budokai 2") != std::string::npos ? "B2"
               : iso.find("Budokai 3") != std::string::npos ? "B3"
               : iso.find("Budokai") != std::string::npos ? "B1"
               : "Mod";
  }
  // Repetidos (8/11): los anadidos que son el mismo lugar que uno nativo salen del selector si no se pide verlos.
  // No jugables (12/11, ESC-JUGABLES): los que no sirven de Duelo (medidos con tools/pruebas.py, tabla en
  // studies 5/ENTREGAS/ESCENARIOS_JUGABLES.md). Listas explicitas en res/datos: solo se ocultan; los archivos siguen ahi.
  const auto ocultar = [&](const char* archivo, const char* seccion_ok, const char* motivo) {
    std::ifstream in(rex::filesystem::GetExecutableFolder() / "res" / "datos" / archivo);
    std::string line;
    bool seccion = false;
    while (std::getline(in, line)) {
      line = Limpia(line);
      if (line.empty() || line.front() == '#') continue;
      if (line.front() == '[') {
        seccion = line == seccion_ok;
        continue;
      }
      const auto eq = line.find('=');
      if (!seccion || eq == std::string::npos) continue;
      const std::string mod = Valor(line.substr(0, eq)), dato = Valor(line.substr(eq + 1));
      for (auto& a : altas)
        if (a.mod == mod && !a.oculta) {
          a.oculta = true;
          a.repetida = std::strcmp(seccion_ok, "[repetidos]") == 0;
          if (arranque) REXLOG_INFO("dbz3 escenarios: '{}' no sale en el selector: {} '{}' ({})", a.mod, motivo, dato, archivo);
        }
    }
  };
  if (!REXCVAR_GET(dbz3_escenarios_repetidos))
    ocultar("escenarios_repetidos.toml", "[repetidos]", "es el mismo lugar que");
  if (!REXCVAR_GET(dbz3_escenarios_no_jugables))
    ocultar("escenarios_no_jugables.toml", "[no_jugables]", "no es jugable:");
  for (auto& a : altas) if (!a.menu) a.menu = a.entrada + 100;
  return altas;
}

void CargarDeMods(rex::memory::Memory* memory) {
  g_altas.clear();
  g_publicas = g_visibles = 0;
  g_exceso = false;
  g_mem = memory;
  if (!memory) return;
  g_altas = LeerAltas(true);
  std::erase_if(g_altas, [](const Alta& a) {
    const bool mal = a.entrada < 5000 || a.tema < 0 || a.tema >= kSerie;
    if (mal) REXLOG_WARN("dbz3 escenarios [{}]: alta no seleccionable (entrada {} < 5000 o tema {} fuera de 0..16)", a.mod,
                         a.entrada, a.tema);
    return mal;
  });
  // Tope por el byte del registro elegido (+30 de 0x824BA110 = 0x824BA12E): el guest lo escribe con `stb`
  // desde la tabla u16 0x82373384 (generated/dbz3_recomp.40.cpp:16122) y lo lee CON SIGNO en sub_820FFA80
  // (`lbz` + `extsb`, generated/dbz3_recomp.43.cpp:7595-7598 y 7695-7700). Por tanto el byte vale 0..127 como maximo:
  // 127-17 = 110 altas (medido por tools/c3_banco.py). Con dbz3_escenarios_238, el gancho de sub_820C26E0 (SinSigno)
  // deshace el signo y vale el byte entero: 255-17 = 238.
  constexpr size_t kMaxAltas110 = 110, kMaxAltas238 = 238;
  static_assert(kMaxAltas110 <= size_t(127) - size_t(kSerie), "el byte +30 se lee con signo: 127-17 = 110 altas");
  static_assert(kMaxAltas238 <= size_t(255) - size_t(kSerie), "el byte +30 es de 8 bits: 255-17 = 238 altas");
  const size_t kMaxAltas = REXCVAR_GET(dbz3_escenarios_238) ? kMaxAltas238 : kMaxAltas110;
  g_exceso = g_altas.size() > kMaxAltas;
  g_publicas = dbz3::stages::WideStages() ? g_altas.size() : std::min(g_altas.size(), kMaxAltas);
  if (g_exceso) REXLOG_INFO("SE30 {} altas, límite {}. Catálogo local completo, sin renumerar el prefijo de {}",
                            g_altas.size(), kMaxAltas, g_publicas);
  const auto fin = g_altas.begin() + g_publicas;
  g_visibles = uint32_t(std::stable_partition(g_altas.begin(), fin,
                          [](const Alta& a) { return !a.oculta; }) - g_altas.begin());
  std::stable_partition(fin, g_altas.end(), [](const Alta& a) { return !a.oculta; });
  // Contrato de zona B (frente 07): `zona_b = <entrada del alta A>`. Si no existe esa alta, o apunta a si
  // misma, se ignora el cambio: ComprobarZonaB nunca debe recargar un registro que no esta cargado.
  for (auto& a : g_altas) {
    if (!a.zona_b) continue;
    const bool existe = std::any_of(g_altas.begin(), g_altas.end(),
                                    [&](const Alta& b) { return b.entrada == a.zona_b; });
    if (!existe || a.zona_b == a.entrada) {
      REXLOG_WARN("dbz3 escenarios [{}]: zona_b={} ignorada (no hay alta con esa entrada o es la misma)", a.mod,
                  a.zona_b);
      a.zona_b = 0;
    }
  }
  // las tablas viven en .data: escribibles para prestar el registro anfitrion
  if (auto* heap = memory->LookupHeap(kRecs))
    heap->Protect(kRecs & ~0xFFFu, 0x2000, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite);
  for (size_t k = 0; k < g_altas.size(); ++k)
    REXLOG_INFO("dbz3 escenarios: alta {} = '{}' / '{}' (mod {}, entrada {})", kSerie + int(k), g_altas[k].nombre,
                Nombre(kSerie + int(k), 5), g_altas[k].mod, g_altas[k].entrada);
  std::string lista;   // para pantallas propias y pruebas: los nombres en el idioma del jugador
  for (int r = 0; r < Total(); ++r) lista += (r ? ", " : "") + std::to_string(r) + " " + Nombre(r);
  REXLOG_INFO("dbz3 escenarios: nombres (idioma {}): {}", dbz3::settings::Language(), lista);
}

}  // namespace dbz3::escenarios

// ---------------------------------------------------------------------------------------------------
// FRENTE 12 - AZAR EN LA REVANCHA (mod opcional dbz3_escenarios_revancha_aleatoria). La casilla "?" del
// selector (mn_StageSel) elige un escenario al azar AL CONFIRMAR: la casilla confirmada se guarda en el
// byte 0x824BA129 (global 0x824BA110, datos del selector; la escribe mn_StageSel en su byte +25; valor 12
// = "?"): generated/dbz3_recomp.40.cpp:16028-16031. El combate guarda ya el registro elegido en obj+340,
// asi que la revancha nativa ("Luchar otra vez") repetia el mismo. Aqui, con la cvar activa y el combate
// venido del "?", se elige un registro nuevo en cada recarga posterior (la primera respeta lo elegido).
// Solo casillas visibles (0..10 y las altas; sin los campos de IW de los minijuegos). Online el valor sale
// de la semilla compartida (netplay.cpp Session::AzarCompartido) para que los dos PCs elijan lo mismo.
// ---------------------------------------------------------------------------------------------------
namespace dbz3::escenarios {
namespace {
constexpr dbz3::GA kSelDatos = 0x824BA110;   // datos del selector del Duelo (mn_StageSel; netplay kUiSnap)
constexpr uint32_t kSelCasilla = 12;         // la casilla "?" (aleatorio) de la lista del selector
bool g_aleatorio = false;                    // el combate en curso vino de la casilla "?"
std::atomic<bool> g_azar_pendiente{false};               // SEL01: el resultado ya manda al selector a confirmar el "?"
std::atomic<int> g_azar_fase{0};                         // 0..2 deja ver la casilla, 3..7 pulsa A, luego 8 = fin

// Indice de registro al azar de las casillas visibles (mismo reparto que hub_menu.cpp Stage(): 0..10 de
// serie + las altas). Nunca 11..16 (variantes) ni los campos de IW.
int RegistroAzar(uint32_t azar) {
  if (g_elegido_local && !g_azar_local.empty() && !dbz3::net::Session::Get().active())
    return g_azar_local[azar % g_azar_local.size()];
  const int n = 11 + Visibles();
  if (n <= 0) return 0;
  const int k = int(azar % uint32_t(n));
  return k <= 10 ? k : kSerie + (k - 11);
}

// Registro al azar distinto de `i`. El mapeo k->registro no es contiguo (0..10 y 17+), asi que sumar 1 al
// azar podia caer otra vez en el mismo (medido en tools/c3_banco.py con N=3). Se reintenta y, si aun asi
// no cambia, se toma el siguiente permitido.
int g_ultimo_azar = -1;   // SLOTS_ESC-07: escenario del combate anterior del "?": la revancha no lo repite
int RegistroDistinto(int i, uint32_t azar) {
  if (g_elegido_local && !g_azar_local.empty() && !dbz3::net::Session::Get().active()) {
    for (size_t j = 0; j < g_azar_local.size(); ++j) {
      const int r = RegistroAzar(azar + uint32_t(j));
      if (r != i && (r != g_ultimo_azar || g_azar_local.size() <= 2)) return r;
    }
    return i;
  }
  int nuevo = RegistroAzar(azar);
  if (nuevo == i) {
    for (uint32_t intento = 1; intento <= 16; ++intento) {
      nuevo = RegistroAzar(azar + intento);
      if (nuevo != i) break;
    }
    if (nuevo == i) {
      if (i >= kSerie) nuevo = (i - kSerie + 1 < Visibles()) ? i + 1 : 0;
      else nuevo = (i + 1) % 11;
    }
  }
  for (uint32_t intento = 17; (nuevo == g_ultimo_azar || nuevo == i) && intento < 64; ++intento)
    nuevo = RegistroAzar(azar + intento);   // tampoco el de la vez anterior (si hay mas de dos escenarios)
  return nuevo;
}
}  // namespace

// Registro de la revancha aleatoria, o -1 si no cambia (-1 = usar el que trae obj+340).
int RevanchaAzar(uint8_t* base, int i) {
  if (!REXCVAR_GET(dbz3_escenarios_revancha_aleatoria)) {
    g_aleatorio = false;
    return -1;
  }
  // el combate no vino del "?", o no es un Duelo (el byte del selector se queda del ultimo Duelo)
  if (REX_LOAD_U8(kSelDatos + 25) != uint8_t(kSelCasilla) || REX_LOAD_U8(kSelDatos + 1) != 2 || dbz3::hub::OwnBattle()) {
    g_aleatorio = false;
    return -1;
  }
  if (!g_aleatorio) {   // primera carga del combate aleatorio: se respeta lo que eligio el juego (si cabe en una pagina)
    g_aleatorio = true;
    g_ultimo_azar = i;
    if ((g_elegido_local && !dbz3::net::Session::Get().active()) || Visibles() <= kCeldas) return -1;   // con paginas, el "?" del juego solo ve la actual: se elige entre todas
  }
  const uint32_t azar = dbz3::net::Session::Get().AzarCompartido(uint32_t(i) * 0x9E3779B9u + 0x1234u);
  const int nuevo = RegistroDistinto(i, azar);
  g_ultimo_azar = nuevo;
  REXLOG_INFO("dbz3 escenarios: revancha aleatoria: registro {} -> {} ('{}')", i, nuevo, Nombre(nuevo, 1));
  return nuevo;
}

// SLOTS_ESC-04: registro del "?" elegido entre todos, o -1 (sin cambio). Solo en la carga que sigue al selector (su ultimo
// fotograma hace menos de 8 s; la revancha nativa no pasa por el y repite lo elegido, como el original) y solo con la rueda
// desplazada: con <= kCeldas altas el "?" del juego ya ve todas. Con la revancha aleatoria encendida, ella ya lo hace.
int AzarTodos(uint8_t* base, int i) {
  if (g_elegido_local && !dbz3::net::Session::Get().active()) return -1;  // ya se sorteó al confirmar
  static int64_t usado = -1;   // fotograma del selector ya consumido (una sola vez por paso por el selector)
  const int64_t visto = g_selector_visto.load();
  if (!REXCVAR_GET(dbz3_esc_azar_todos) || REXCVAR_GET(dbz3_escenarios_revancha_aleatoria) || Visibles() <= kCeldas ||
      REX_LOAD_U8(kSelDatos + 25) != uint8_t(kSelCasilla) || visto == usado ||
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() -
              visto > 8000)
    return -1;
  usado = visto;
  const int nuevo = RegistroAzar(dbz3::net::Session::Get().AzarCompartido(uint32_t(i) * 0x9E3779B9u + 0x4321u));
  REXLOG_INFO("dbz3 escenarios: \"?\" entre todos ({}): registro {} -> {} ('{}')", 11 + Visibles(), i, nuevo,
              Nombre(nuevo, 1));
  return nuevo;
}

// SLOTS_ESC-07: el flujo automatico de la revancha ya no usa el canal de pruebas (dbz3_input.req): pulsa los
// botones por el mismo XamInputGetState que lee el juego (mando virtual de net::InyectarPad, el que usan las
// cinematicas) y los suelta a los pocos fotogramas. Con la cvar apagada no se inyecta nada.
// Todo va por el hilo de la interfaz (TickRevanchaUi, desde main.cpp): el menu final y la seleccion de personajes no
// pasan por ningun gancho de combate. El tiempo va en ms (la interfaz no corre a 60 Hz fijos).
namespace {
constexpr int kPadA = 0x1000, kPadB = 0x2000, kPadArriba = 0x0001, kPadAbajo = 0x0002;   // X_INPUT_GAMEPAD
std::atomic<int64_t> g_pad_hasta{0};   // ms (reloj de AhoraMs) hasta los que sigue pulsado el boton; 0 = nada
std::atomic<int64_t> g_pad_suelta{0};  // ms a los que se devuelve el mando real
std::atomic<bool> g_pad_activo{false};
int64_t g_azar_t0 = 0, g_azar_ult_a = 0;   // arranque del menu final y ultimo A (solo hilo de la interfaz)
int g_azar_intentos = 0;                    // A dados en este menu final
bool g_azar_abajo = false, g_azar_arriba = false;

int64_t RelojMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void SoltarPad() {
  if (!g_pad_activo.exchange(false)) return;
  dbz3::net::InyectarPad(0, -1);   // vuelve el mando de verdad
}

// Mantiene `botones` en el mando virtual `ms` milisegundos y lo suelta (con 100 ms a cero entre pulsos).
void PulsoPadMs(int botones, int ms) {
  const int64_t ahora = RelojMs();
  g_pad_hasta = ahora + ms;
  g_pad_suelta = ahora + ms + 100;
  g_pad_activo = true;
  dbz3::net::InyectarPad(0, botones);
}

void TickPulsoPad() {
  if (!g_pad_activo) return;
  const int64_t ahora = RelojMs();
  if (g_pad_hasta != 0 && ahora >= g_pad_hasta) {
    g_pad_hasta = 0;
    dbz3::net::InyectarPad(0, 0);
    return;
  }
  if (g_pad_hasta == 0 && ahora >= g_pad_suelta) SoltarPad();
}
}  // namespace

void PulsoRevancha(int botones, int frames) { PulsoPadMs(botones, frames * 17); }   // para escenarios_selector.inl

// SLOTS_ESC-07 (12/11): el menu final de B3 solo trae "Luchar otra vez / Reelegir person. / Menu principal" (B no hace
// nada, y "Luchar otra vez" no recarga el escenario). Con un combate del "?" se baja a "Reelegir person.", se contesta Si
// a su aviso EXIT?, se confirma la seleccion de personajes con A y, al abrirse el selector, ConfirmarAzarEnSelector deja
// el "?" y pulsa A: el combate nuevo se carga por el camino normal (sub_820C26E0), ya con otro registro.
void TickRevanchaUi() {
  TickPulsoPad();
  if (!REXCVAR_GET(dbz3_escenarios_revancha_aleatoria) || !g_aleatorio) {
    SoltarPad();   // apagada a mitad: no dejar el mando virtual puesto
    g_azar_pendiente = false;
    return;
  }
  uint8_t* base = BaseGuest();
  if (!base) return;
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  const uint32_t st = mgr ? REX_LOAD_U32(mgr + 35128) : 0;   // sin gestor (seleccion de personajes): 0
  const int64_t ahora = RelojMs();
  if (!g_azar_pendiente) {
    if (st != 7) return;
    g_azar_pendiente = true;
    g_azar_fase = 0;
    g_azar_t0 = ahora;
    g_azar_ult_a = 0;
    g_azar_intentos = 0;
    g_azar_abajo = g_azar_arriba = false;
    REXLOG_INFO("dbz3 escenarios: revancha: menu final -> reelegir (mando virtual)");
    return;
  }
  if (g_azar_fase > 0) return;   // el selector ya esta abierto: lo lleva ConfirmarAzarEnSelector
  const int64_t t = ahora - g_azar_t0;
  if (g_pad_activo) return;       // un pulso en curso
  // el menu no acepta mando en sus primeros fotogramas (el primer abajo se perdia y A elegia "Luchar otra vez")
  if (!g_azar_abajo && t >= 1000 && st == 7) {
    g_azar_abajo = true;
    PulsoPadMs(kPadAbajo, 150);
    REXLOG_INFO("dbz3 escenarios: revancha: abajo");
  } else if (g_azar_abajo && !g_azar_arriba && g_azar_intentos == 1 && t >= 2200) {   // aviso EXIT? Si/No con el cursor en No
    g_azar_arriba = true;
    PulsoPadMs(kPadArriba, 150);
    REXLOG_INFO("dbz3 escenarios: revancha: arriba (Si)");
  } else if (g_azar_abajo && t >= 1500 && ahora - g_azar_ult_a >= 700 && g_azar_intentos < 24 &&
             (g_azar_intentos != 1 || g_azar_arriba)) {
    ++g_azar_intentos;
    g_azar_ult_a = ahora;
    PulsoPadMs(kPadA, 150);
    REXLOG_INFO("dbz3 escenarios: revancha: A {} (estado {}, pantalla {})", g_azar_intentos, st,
                int(REX_LOAD_U8(dbz3::GA(0x824BA110))));
  } else if (t > 40000) {   // sin llegar al selector: se deja (no pulsar A a ciegas para siempre)
    g_azar_pendiente = false;
    SoltarPad();
    REXLOG_INFO("dbz3 escenarios: revancha: no llego al selector (estado {})", st);
  }
}
// SLOTS_ESC-03: el registro 128..255 llega como -128..-1 (byte +30 leido con signo en sub_820FFA80). Solo con
// dbz3_escenarios_238 y solo si es un alta que existe; apagado, el indice pasa tal cual (como antes).
int SinSigno(int i) {
  if (dbz3::stages::stage_window.active() &&
      (dbz3::stages::WideStages() || (g_elegido_local && !dbz3::net::Session::Get().active())))
    return dbz3::stages::stage_window.combat(i);
  if ((dbz3::stages::WideStages() || (g_elegido_local && !dbz3::net::Session::Get().active())) &&
      i >= -128 && i < -1 && i + 256 < TotalLocal()) return i + 256;
  return REXCVAR_GET(dbz3_escenarios_238) && i >= -128 && i < 0 && i + 256 < Total() ? i + 256 : i;
}
}  // namespace dbz3::escenarios

// Carga del escenario del combate (obj+340 = indice de registro).
DBZ3_HOOK_EU(sub_820C26E0) {
  const uint32_t obj = ctx.r3.u32;
  int i = dbz3::escenarios::SinSigno(int16_t(REX_LOAD_U16(obj + 340)));
  if (std::getenv("DBZ3_SONDA_ESCENARIO")) REXLOG_INFO("SE30 combate registro={}", i);
  dbz3::escenarios::RecordarObj(obj);   // frente 07: para recargar el escenario al pasar de zona
  if (const int t = dbz3::escenarios::AzarTodos(base, i); t >= 0 && t != i) {   // SLOTS_ESC-04
    i = t;
    REX_STORE_U16(obj + 340, uint16_t(dbz3::stages::stage_window.save(i)));   // la revancha nativa repite este, como el original repite el suyo
  }
  if (const int rev = dbz3::escenarios::RevanchaAzar(base, i); rev >= 0 && rev != i) {   // frente 12: revancha aleatoria
    i = rev;
    REX_STORE_U16(obj + 340, uint16_t(dbz3::stages::stage_window.save(i)));   // se queda: la proxima revancha vuelve a barajar
  }
  const int j = dbz3::escenarios::Traducir(base, i);
  dbz3::clima::EscenarioPedido();
  dbz3::escenarios::CamInicioReiniciar();
  if (j != i) REX_STORE_U16(obj + 340, uint16_t(j));
  orig(ctx, base);
  if (j != i) REX_STORE_U16(obj + 340, uint16_t(dbz3::stages::stage_window.save(i)));   // "otra vez" vuelve a pedir el alta
}


REXCVAR_DEFINE_BOOL(dbz3_b2_nieve_nativa, true, "DBZ3/Dev",   // ON 4/12: densidad = PAL (35 celdas, 420 copos, IW09 s.3); solo nitidez HD frente al suavizado PS2
                    "Experimental: nevada ambiental PAL de Montanas nevadas con el emisor 3D de B3 HD (al cargar)");
REXCVAR_DEFINE_BOOL(dbz3_b2_nieve_copos_pal, true, "DBZ3/Dev",
                    "Montanas nevadas B2: copos PAL (atlas = entrada 0 del banco FX, PAL 1B38F0; quad en tira Xenos)");

DBZ3_EXTERN_EU(dbz3eu_sub_820BD3D8);
DBZ3_EXTERN_EU(dbz3eu_sub_82155818);
DBZ3_EXTERN_EU(dbz3eu_sub_820A5818);
DBZ3_EXTERN_EU(dbz3eu_sub_822F3E90);
REX_EXTERN(sub_820A5BC0);
REX_EXTERN(sub_822F56C0);

namespace dbz3::escenarios {
namespace {
constexpr uint32_t kEntradaNieveD12 = 5007;
constexpr uint32_t kPasoPalNieveD12 = 0x3F99999Au;  // B2 PAL mgr+0x142EC -> 1D5610 -> 6219C8, 1.2 a 50 Hz
constexpr uint32_t kTamRaizNieveD12 = 80;
constexpr uint32_t kTexNieveD12 = 8;
// Scratch propio para una celda, no para un cuadro entero. El draw UP
// (8223BEC0) copia sus vértices al stream GPU antes de retornar.
constexpr uint32_t kMaxCoposD12 = 2048;
constexpr uint32_t kArenaD12 = kMaxCoposD12 * 6 * 24;
uint32_t g_scratch_d12 = 0;
uint32_t g_medida_d12 = 0;
struct LoteD12 {
  bool preparando = false;
  uint32_t arena = 0, original[3]{}, copos = 0, dibujos = 0, pico = 0;
  // PAL 213B20 teje los copos UNA vez (137430 por partícula) y el resto de
  // celdas solo hace CALL DMA (0x50000000) al mismo paquete con otra matriz.
  // HD 82152190 re-emite cada vértice por celda (26-43 celdas: 45 FPS).
  // Aquí: celda 1 emite y se guarda su abanico; las demás lo reponen.
  uint32_t celda = 0, sink = 0, vertices = 0, repuestas = 0, c264 = 0, f32 = 0;
  uint8_t f28 = 0;
  int comparada = -1;  // DBZ3_TEST_NIEVE_D12: 1 si la celda 2 emitida == caché
};
thread_local LoteD12 g_lote_d12;
thread_local std::vector<uint8_t> g_cache_d12;
uint8_t* g_nieve_d12_base = nullptr;
uint32_t g_nieve_d12_raiz = 0;
bool g_nieve_d12_dibujada = false;

void RestaurarArenaD12(uint8_t* base) {
  auto& lote = g_lote_d12;
  if (!lote.arena) return;
  lote.pico = std::max(lote.pico, REX_LOAD_U32(lote.arena + 8) - g_scratch_d12);
  for (uint32_t i = 0; i < 3; ++i) REX_STORE_U32(lote.arena + i * 4, lote.original[i]);
  lote.arena = 0;
}

bool NieveD12Montada(uint8_t* base) {
  // G+0 es la ranura del motor (16), no el ordinal del mod (17, 20...).
  return REXCVAR_GET(dbz3_b2_nieve_nativa) && !REXCVAR_GET(dbz3_nieve_propia) &&
         g_activa >= kSerie && g_activa < TotalLocal() && g_mem && !dbz3::net::Session::Get().active() &&
         g_altas[size_t(g_activa - kSerie)].entrada == kEntradaNieveD12 &&
         REX_LOAD_U32(kG) == kAnfitrion && REX_LOAD_U32(kRecs + kAnfitrion * kRec + 0x10) == kEntradaNieveD12 &&
         REX_LOAD_U32(kG + 64) < 2;
}
}  // namespace

// Solo para DBZ3_TEST_BATTLE: resolver por entrada, sin reordenar ni sustituir un alta ajena.
int AltaNieveD12Prueba() {
  int alta = -1;
  for (int i = kSerie; i < Total(); ++i) {
    if (g_altas[size_t(i - kSerie)].entrada != kEntradaNieveD12) continue;
    if (alta >= 0) {
      REXLOG_WARN("dbz3 B2 SNOW: entrada 5007 ambigua (altas {} y {}); prueba no lanzada", alta, i);
      return -1;
    }
    alta = i;
  }
  if (alta < 0) REXLOG_WARN("dbz3 B2 SNOW: falta el alta de la entrada 5007; prueba no lanzada");
  else REXLOG_INFO("dbz3 B2 SNOW: prueba entrada 5007 resuelta a alta {}", alta);
  return alta;
}
}  // namespace dbz3::escenarios

#include "escenarios_b2_horizonte.inl"

// Emitir posición (820A4CB8/EU 820A4910); sin reserva no hay copia,
// ni cambio del formato ni incremento del contador de vértices.
DBZ3_HOOK(sub_820A4CB8, dbz3eu_sub_820A4910) {
  const uint32_t objeto = ctx.r3.u32;
  const auto fuente = ctx.r4.u64;
  const auto retorno = ctx.lr;
  ctx.r3.u64 = REX_LOAD_U32(objeto + 4);
  ctx.r4.u64 = 1;
  ctx.r5.u64 = 12;
  ctx.lr = dbz3::GuestAddr(0x820A4D04u, 0x820A495Cu);
  DBZ3_CALL2(sub_820A5BC0, dbz3eu_sub_820A5818)(ctx, base);
  if (ctx.r3.u32) {
    const uint32_t flags = REX_LOAD_U32(objeto + 32);
    if (!(flags & 1)) {
      REX_STORE_U32(objeto + 32, flags | 1);
      REX_STORE_U8(objeto + 28, uint8_t(REX_LOAD_U8(objeto + 28) + 12));
    }
    ctx.r4.u64 = fuente;
    ctx.r5.u64 = 12;
    ctx.lr = dbz3::GuestAddr(0x820A4D10u, 0x820A4968u);
    DBZ3_CALL2(sub_822F56C0, dbz3eu_sub_822F3E90)(ctx, base);
    ctx.r11.u64 = REX_LOAD_U32(objeto + 24) + 1;
    REX_STORE_U32(objeto + 24, ctx.r11.u32);
  }
  ctx.lr = retorno;
}

// BU2/BU4 (22/12): tabla PAL 0x373260, una rutina por escenario. Tras montar la zona enciende (1AFA60) sus piezas
// EN PIE: los edificios de la Ciudad (1B3AE0: A=2, B=9 y 10), la torre y el suelo rompibles de los demas. La funcion
// de tema generica de B3 no las conoce y faltaban hasta que el guion de la transicion las quitaba (0 tareas).
DBZ3_EXTERN_EU(dbz3eu_sub_820C1370);
DBZ3_EXTERN_EU(dbz3eu_sub_820BD608);
DBZ3_EXTERN_EU(dbz3eu_sub_820BE1B0);
DBZ3_EXTERN_EU(dbz3eu_sub_820BD5B8);
struct PiezaB2 { uint32_t entrada, raices, zona, id; int estado; };   // estado -1 = no lo toca el original
constexpr PiezaB2 kPiezasB2[] = {
    {5000, 6, 1, 5, 0},                                             // 1B3070 Base Red Ribbon
    {5002, 3, 0, 1, 0},                                             // 1B2E30 Templo de Kami
    {5004, 6, 0, 1, -1}, {5004, 6, 1, 5, 1},                        // 1B2C60 Llanura
    {5007, 7, 0, 3, -1},                                            // 1B38F0 Montanas nevadas
    {5008, 11, 0, 2, -1}, {5008, 11, 1, 9, 0}, {5008, 11, 1, 10, 0},  // 1B3AE0 Ciudad
};
void PiezasEnPieB2(PPCContext& ctx, uint8_t* base) {
  using namespace dbz3::escenarios;
  if (!AltaActiva() || g_activa < kSerie || g_activa >= TotalLocal() || REX_LOAD_U32(kG) != kAnfitrion) return;
  const uint32_t entrada = g_altas[size_t(g_activa - kSerie)].entrada, zona = REX_LOAD_U32(kG + 64);
  const uint32_t n = REX_LOAD_U32(kG + 56), regs = REX_LOAD_U32(kG + 60);
  const auto ok = [](uint32_t p) { return p >= 0x10000000u && p < 0xF0000000u; };
  for (const auto& p : kPiezasB2) {
    // Un bin viejo con las raices renumeradas no trae el mismo numero de piezas: no encender otra por error.
    if (p.entrada != entrada || p.zona != zona || p.raices != n || !ok(regs)) continue;
    const uint32_t reg = regs + 32 * p.id, est = REX_LOAD_U32(reg + 4), amm = REX_LOAD_U32(reg + 8), uv = REX_LOAD_U32(reg + 12);
    PPCContext c = ctx;
    c.r3.u64 = p.id;
    DBZ3_CALL_EU(sub_820C1390)(c, base);
    if (p.estado >= 0 && ok(est)) {
      c = ctx, c.r3.u64 = est, c.r4.u64 = uint32_t(p.estado);
      DBZ3_CALL_EU(sub_820BD678)(c, base);
    }
    if (ok(amm)) {   // quieta en su cuadro 0, como PAL 1B2CD4
      REX_STORE_U32(amm + 4, 0), REX_STORE_U32(amm + 24, 0);
      c = ctx, c.r3.u64 = reg;
      DBZ3_CALL_EU(sub_820BE1D0)(c, base);
    }
    if (ok(uv)) {
      REX_STORE_U32(uv + 4, 0), REX_STORE_U32(uv + 24, 0);
      c = ctx, c.r3.u64 = reg;
      DBZ3_CALL_EU(sub_820BD628)(c, base);
    }
    REXLOG_INFO("dbz3 B2 piezas: entrada {} zona {} raiz {} en pie (estado {})", entrada, zona, p.id, p.estado);
  }
}

// PAL 1B38F0 monta SNOW tanto en A como en B, aparte del 0x96 de las
// escenas. HD 820C4788/820C4778 contiene el mismo tipo de emisor, pero con
// otros parametros y efectos colaterales del tema; replicar solo su alta SNOW.
DBZ3_HOOK_EU(sub_820C13A8) {
  orig(ctx, base);
  using namespace dbz3::escenarios;
  g_nieve_d12_dibujada = false;
  g_medida_d12 = 0;
  PiezasEnPieB2(ctx, base);
  if (!NieveD12Montada(base)) return;

  const uint32_t registro = REX_LOAD_U32(kG + 44);
  if (!registro) return;
  PPCContext c = ctx;
  c.r3.u64 = registro;
  // 640 es el atlas del donante (sin textura ID 8); 639 conserva FXHD[0] de PAL.
  c.r4.u64 = 639;
  DBZ3_CALL_EU(sub_820B0CF8)(c, base);
  uint32_t atlas = c.r3.u32;
  // PAL 1B38F0: atlas = 1A6A40(DAT_00373498, 0), la entrada 0 del banco FX del
  // escenario (FXHD del pack), no el registro del donante. La 639 nunca se
  // rellena: tomar la misma entrada 0 del banco que usan los efectos B2.
  if (!atlas && REXCVAR_GET(dbz3_b2_nieve_copos_pal)) {
    if (!g_b2_leido) { std::vector<Clip> cam; (void)LeerClips(1, cam); }
    auto& f = g_b2_motor.fondo;
    if (g_b2.grupo == 7 && f.grupo_fx != 7) { f.banco_fx = f.n_fx = 0; f.grupo_fx = 7; }
    if (g_b2.grupo == 7 && f.CargarFx(ctx, base, g_b2)) atlas = REX_LOAD_U32(f.banco_fx + 32);
  }
  constexpr uint32_t tex = kTexNieveD12;
  const uint32_t tabla = atlas ? REX_LOAD_U32(atlas + 20) : 0;
  REXLOG_INFO("dbz3 B2 SNOW diag: registro {:08X} atlas {:08X} tag {:08X} n {} tabla {} tex8 {:08X}", registro, atlas,
              atlas ? REX_LOAD_U32(atlas) : 0u, atlas ? REX_LOAD_U32(atlas + 16) : 0u, tabla,
              (atlas && tabla >= 32) ? REX_LOAD_U32(atlas + tabla + 4 * tex) : 0u);
  if (!atlas || REX_LOAD_U32(atlas) != 0x21415A54u ||
      REX_LOAD_U32(atlas + 24) != 0 || REX_LOAD_U32(atlas + 16) <= tex ||
      tabla < 32 || !REX_LOAD_U32(atlas + tabla + 4 * tex)) {
    REXLOG_WARN("dbz3 B2 SNOW: falta el atlas PAL preparado por D12 en la casilla 639 (ID 8)");
    return;
  }

  // El motor conserva los punteros al arbol mientras la tarea vive. Una
  // copia inmutable por imagen/heap, nunca modificar la plantilla compartida.
  if (g_nieve_d12_base != base) { g_nieve_d12_base = base; g_nieve_d12_raiz = 0; g_scratch_d12 = 0; }
  if (!g_scratch_d12) {
    g_scratch_d12 = g_mem->SystemHeapAlloc(kArenaD12, 128);
    if (!g_scratch_d12) {
      REXLOG_WARN("dbz3 B2 SNOW: sin scratch propio; omitir alta D12");
      return;
    }
  }
  if (!g_nieve_d12_raiz) {
    constexpr uint32_t plantilla = 0x82323EA0u;  // misma VA en los dos cuerpos
    if (REX_LOAD_U32(plantilla + 4) != 0x10006 || REX_LOAD_U32(plantilla + 80 + 4) != 0x20006 ||
        REX_LOAD_U32(plantilla + 16) != 0x534E4F57u || REX_LOAD_U32(plantilla + 80 + 16) != 0x534E4F57u) return;
    const uint32_t raiz = g_mem->SystemHeapAlloc(kTamRaizNieveD12 + 112, 16);
    if (!raiz) return;
    const uint32_t nodo = raiz + kTamRaizNieveD12;
    std::memcpy(base + raiz, base + plantilla, kTamRaizNieveD12 + 112);
    REX_STORE_U32(raiz + 36, nodo);
    REX_STORE_U32(raiz + 48, 0x43AF0000u);  // PAL 373AA0+0x30: umbral (comprobado antes del bucle)
    REX_STORE_U32(raiz + 52, 0x43AF0000u);  // PAL +0x34: tasa por unidad de reloj
    REX_STORE_U32(raiz + 56, 0xC1A00000u);  // PAL +0x38: Vy=-20
    REX_STORE_U32(raiz + 64, 0x41000000u);  // PAL 214250: Vx = 8*azar - 4
    REX_STORE_U32(raiz + 68, 0xC0800000u);
    REX_STORE_U32(raiz + 72, 0x41000000u);  // Vz = 8*azar - 4
    REX_STORE_U32(raiz + 76, 0xC0800000u);
    for (uint32_t off = 48; off <= 64; off += 4) REX_STORE_U32(nodo + off, 0x3F800000u);
    // PAL 214200 copia .7, pero 137430 usa los coeficientes de 1317A0
    // (foco*escala*0.5); HD 82152190 construye centro +/- semieje directamente.
    constexpr uint32_t semieje = 0x3EB33333u;   // .7/2 exacto en binary32
    REX_STORE_U32(nodo + 68, semieje);
    REX_STORE_U32(nodo + 72, semieje);
    REX_STORE_U32(nodo + 76, tex);               // PAL 0x373AF0+0x48: ID de textura, no ID del bloque
    REX_STORE_U32(nodo + 80, 0x42A00000u);       // PAL +0x4C: cubo inicial 80^3 y paso del mosaico
    REX_STORE_U32(nodo + 84, 0x42200000u);       // PAL +0x50: culling de celda, 40
    REX_STORE_U32(nodo + 88, 4);                 // PAL +0x54: 2*4+1 celdas por eje
    REX_STORE_U32(nodo + 92, 4);                 // PAL +0x58: límite de profundidad 4*80
    REX_STORE_U32(nodo + 96, 0x82389470u);       // mismo enlace del setup nativo US/EU
    REX_STORE_U32(nodo + 100, dbz3::GuestAddr(0x824E6720u, 0x824E6710u));
    g_nieve_d12_raiz = raiz;
  }

  // Prioridad/flags, callbacks de dibujo/paso y carga de textura: solo el
  // primer nodo de 820C4788/820C4778. La limpieza de zona nativa posee la tarea.
  c = ctx;
  // PAL: nevada 84000000 tras los efectos del guion (1AFC50: 82000000). En HD
  // esos efectos van a 85000000 (820C1098): ir justo detrás, o la nube tapa los copos.
  c.r3.u64 = REXCVAR_GET(dbz3_b2_nieve_copos_pal) ? 0x85000001u : 0x84000000u;
  c.r4.u64 = dbz3::GuestAddr(0x8201D600u, 0x8201D5F0u);
  c.r5.u64 = 0;
  c.r6.u64 = dbz3::GuestAddr(0x820C46E0u, 0x820C4670u);
  c.r7.u64 = dbz3::GuestAddr(0x820C45A8u, 0x820C4588u);
  DBZ3_CALL2(sub_820BD448, dbz3eu_sub_820BD3D8)(c, base);
  const uint32_t tarea = c.r3.u32;
  if (!tarea) return;
  REX_STORE_U32(tarea + 32, REX_LOAD_U32(tarea + 32) | 0x800u);
  std::memset(base + tarea + 48, 0, 128);  // Igual que el setup SNOW US/EU.
  REX_STORE_U32(tarea + 48, atlas);
  c = ctx;
  c.r3.u64 = g_nieve_d12_raiz;
  c.r4.u64 = 0x02000004u;
  c.r5.u64 = 0;
  DBZ3_CALL2(sub_82155858, dbz3eu_sub_82155818)(c, base);
  REX_STORE_U32(tarea + 52, c.r3.u32);
  REXLOG_INFO("dbz3 B2 SNOW: zona {}, tarea {:08X}, emisor {:08X}, atlas {:08X}",
              REX_LOAD_U32(kG + 64), tarea, c.r3.u32, atlas);
}

// PAL 214250 deja 420 semillas tras la primera pasada: compara <350 una
// sola vez y despues consume 350*1.2 de golpe. HD conserva el mismo bucle,
// pero empieza con delta=1. Traducir ese primer lote sin cambiar la tasa
// ni el reloj de otros efectos. El paso de las partículas sigue siendo HD.
DBZ3_HOOK(sub_821544E8, dbz3eu_sub_821544A8) {
  using namespace dbz3::escenarios;
  if (g_nieve_d12_base != base || !g_nieve_d12_raiz || !NieveD12Montada(base) ||
      REX_LOAD_U32(ctx.r3.u32 + 20) != g_nieve_d12_raiz) return orig(ctx, base);
  const uint32_t raiz = ctx.r3.u32;
  const uint32_t hijo = REX_LOAD_U32(raiz + 40);
  // 821544E8/821544A8 (US/EU): lis -32188 -> 0x82440000,
  // addi -27984 -> 0x824392B0, lfs 8(r28) -> 0x824392B8.
  constexpr uint32_t reloj = 0x824392B8u;
  const uint32_t delta = REX_LOAD_U32(reloj);
  if (!hijo || hijo == raiz + 48 || REX_LOAD_U32(hijo + 76) || REX_LOAD_U32(hijo + 36) ||
      LeeFl(reloj) <= 0.0f) return orig(ctx, base);

  // Paso síncrono del nodo raíz tipo 6; restaura el reloj antes de volver
  // al despachador FX (que sigue con el nodo hijo y las demás tareas).
  REX_STORE_U32(reloj, kPasoPalNieveD12);
  orig(ctx, base);
  REX_STORE_U32(reloj, delta);
  if (std::getenv("DBZ3_TEST_NIEVE_D12"))
    REXLOG_INFO("dbz3 B2 SNOW: semillas zona {}: {} (primer lote PAL)", REX_LOAD_U32(kG + 64), REX_LOAD_U32(hijo + 76));
}

// PAL 213B20 acepta -69,2 < zPAL < 320; el fondo HD tiene Z negativa.
DBZ3_HOOK(sub_8208A8E8, dbz3eu_sub_8208A8B0) {
  using namespace dbz3::escenarios;
  const bool nieve = ctx.lr == dbz3::GuestAddr(0x8215236Cu, 0x8215232Cu) && g_scratch_d12 &&
      g_nieve_d12_base == base && g_nieve_d12_raiz && NieveD12Montada(base) &&
      ctx.r19.u32 && REX_LOAD_U32(ctx.r19.u32 + 20) == g_nieve_d12_raiz + kTamRaizNieveD12;
  orig(ctx, base);
  if (nieve) {
    const uint32_t nodo = g_nieve_d12_raiz + kTamRaizNieveD12;
    const float paso = LeeFl(nodo + 80);
    ctx.f26.f64 = -paso * float(REX_LOAD_U32(nodo + 92));
    ctx.f25.f64 = paso * 0.5f * 1.73f;
  }
}

DBZ3_HOOK(sub_82152190, dbz3eu_sub_82152150) {
  using namespace dbz3::escenarios;
  if (!g_scratch_d12 || !g_nieve_d12_raiz || g_nieve_d12_base != base || !ctx.r3.u32 ||
      REX_LOAD_U32(ctx.r3.u32 + 20) != g_nieve_d12_raiz + kTamRaizNieveD12) return orig(ctx, base);
  if (REX_LOAD_U32(ctx.r3.u32 + 76) > kMaxCoposD12) return;
  g_lote_d12 = {};
  // Solo los dos primeros cuadros medidos comparan la celda 2 en vez de reponerla.
  if (g_medida_d12 < 2 && std::getenv("DBZ3_TEST_NIEVE_D12")) g_lote_d12.comparada = 2;  // 2 = pendiente
  g_cache_d12.clear();
  orig(ctx, base);
  RestaurarArenaD12(base);
  const auto lote = g_lote_d12;
  g_lote_d12 = {};
  // F3A: tambien cuando cambia el numero de celdas (la camara PAL de la prueba llega despues de los 2 primeros cuadros)
  static uint32_t celdas_dichas = 0, cambios = 0;
  if (lote.copos && std::getenv("DBZ3_TEST_NIEVE_D12") &&
      (g_medida_d12 < 2 || (lote.celda != celdas_dichas && cambios++ < 1000))) {
    ++g_medida_d12;
    celdas_dichas = lote.celda;
    REXLOG_INFO("dbz3 B2 SNOW: scratch zona {}: pico {}/{} B por celda; {} copos en {} draws; "
                "celdas {} (repuestas {}), celda2==cache {}",
                REX_LOAD_U32(kG + 64), lote.pico, kArenaD12, lote.copos, lote.dibujos,
                lote.celda, lote.repuestas, lote.comparada);
  }
}

// Begin del emisor, después del flush de cualquier otro objeto anterior.
DBZ3_HOOK(sub_820A4B68, dbz3eu_sub_820A47C0) {
  using namespace dbz3::escenarios;
  auto& lote = g_lote_d12;
  if (lote.preparando && ctx.lr == dbz3::GuestAddr(0x82095A80u, 0x82095A18u)) {
    const uint32_t video = REX_LOAD_U32(ctx.r3.u32 + 4);
    const uint32_t i = REX_LOAD_U32(video + 204);
    if (i < 2) {
      const uint32_t a = video + 136 + 12 * i;
      lote.arena = a;
      lote.sink = ctx.r3.u32;  // 820A4BA8 vacía +12..+32 de este objeto
      for (uint32_t j = 0; j < 3; ++j) lote.original[j] = REX_LOAD_U32(a + 4 * j);
      REX_STORE_U32(a, g_scratch_d12);
      REX_STORE_U32(a + 4, kArenaD12);
      REX_STORE_U32(a + 8, g_scratch_d12);
    }
  }
  orig(ctx, base);
}

DBZ3_HOOK(sub_82085B38, dbz3eu_sub_82085B38) {
  orig(ctx, base);
  // El Begin de la celda siguiente drena la anterior antes de abrir la suya.
  dbz3::escenarios::RestaurarArenaD12(base);
}

// Mantener el flush al final de CADA celda (su matriz cambia), pero no
// el flush entre copos. 820A52B8 recibe cuatro vértices contiguos por fan.
DBZ3_HOOK(sub_82085AF0, dbz3eu_sub_82085AF0) {
  if (dbz3::escenarios::g_lote_d12.arena &&
      ctx.lr == dbz3::GuestAddr(0x821525A4u, 0x82152564u)) return;
  orig(ctx, base);
}

namespace {
// Contexto del callback de ACE29 en la escena Ciudad USA; no se comparte con otros FX.
REXCVAR_DEFINE_BOOL(dbz3_b2_ciudad_ace29_z_pal, true, "DBZ3/Dev", "B2-26: GEQUAL de PAL solo durante el dibujo de ACE29 en Ciudad");
REXCVAR_DEFINE_BOOL(dbz3_b2_ciudad_ace29_vista_pal, true, "DBZ3/Dev", "B2-26: giro PAL en los quads de humo ACE29 de Ciudad (experimental)");
thread_local int g_ciudad29_foto = 0;
thread_local bool g_ciudad29_z_siempre = false;
thread_local bool g_ciudad29_z_pal = false;
struct ProyeccionCiudad29 {
  float c, s, origen[3], derecha[3], arriba[3], tx, ty;
};
thread_local const ProyeccionCiudad29* g_ciudad29_proyeccion = nullptr;
thread_local bool g_ciudad29_en_billboard = false;

void SondaCiudadMatriz(uint8_t* base, const char* origen, uint32_t p, unsigned filas) {
  if (p < 0x10000000u || p >= 0xefffff00u) return;
  for (unsigned i = 0; i < filas; ++i) {
    const uint32_t q = p + i*16;
    REXLOG_INFO("sol_ciudad cuadro={} {} p={:08X} fila={} [{:.9g},{:.9g},{:.9g},{:.9g}]",
                g_ciudad29_foto, origen, p, i, dbz3::escenarios::LeeFl(q),
                dbz3::escenarios::LeeFl(q+4), dbz3::escenarios::LeeFl(q+8), dbz3::escenarios::LeeFl(q+12));
  }
}

// La vista HD de ACE29 entrega el giro con sentido opuesto al GS PAL.
// 8214F4F8 consume esta vista para los ejes, pero el VS conserva la
// proyeccion del escenario. Se compensa esa proyeccion en el DrawUP.
struct VistaCiudad29 {
  uint8_t* base;
  uint32_t p;
  uint32_t original[4][2]{};
  VistaCiudad29(uint8_t* b, uint32_t vista, float giro) : base(b), p(vista) {
    if (!p) return;
    const float c = std::cos(2.f*giro), s = std::sin(2.f*giro);
    for (unsigned i = 0; i < 4; ++i) {
      const uint32_t q = p+16*i;
      original[i][0] = REX_LOAD_U32(q);
      original[i][1] = REX_LOAD_U32(q+4);
      const float x = dbz3::b2vm::Float(original[i][0]), y = dbz3::b2vm::Float(original[i][1]);
      REX_STORE_U32(q, dbz3::b2vm::Bits(c*x+s*y));
      REX_STORE_U32(q+4, dbz3::b2vm::Bits(c*y-s*x));
    }
  }
  ~VistaCiudad29() {
    if (!p) return;
    for (unsigned i = 0; i < 4; ++i) {
      REX_STORE_U32(p+16*i, original[i][0]);
      REX_STORE_U32(p+16*i+4, original[i][1]);
    }
  }
};
}

// Los dos ejes que consume 821532C8 ya se construyeron en 8214F4F8.
REX_HOOK_RAW(sub_821532C8) {
  if (g_ciudad29_foto && REX_LOAD_U32(ctx.r3.u32+76))
    SondaCiudadMatriz(base, "HD billboard(up,right)", 0x824392d0, 2);
  const bool anterior = g_ciudad29_en_billboard;
  g_ciudad29_en_billboard = g_ciudad29_proyeccion != nullptr;
  __imp__sub_821532C8(ctx, base);
  g_ciudad29_en_billboard = anterior;
}

thread_local int g_b2_zdiag_quads = -1;  // sonda DBZ3_TEST_B2_ZDIAG (recurso FX en el cuadro 120)
// Sonda (solo lectura) del sprite de partícula (tipo 0): r3 = lote, r4 = posición, r5 = tamaño ya escalado por g.
REX_EXTERN(__imp__sub_82096910);
REX_HOOK_RAW(sub_82096910) {
  using namespace dbz3::escenarios;
  if (g_b2_zdiag_quads >= 0) {
    static int lineas = 0;
    if (lineas < 80) {
      ++lineas;
      const uint32_t t = ctx.r3.u32, p = ctx.r4.u32, s = ctx.r5.u32;
      REXLOG_INFO("dbz3 B2 zdiag sprite: recurso={} pos=[{:.2f},{:.2f},{:.2f}] tam=[{:.3f},{:.3f}] K={} g=[{},{}] der=[{:.3f},{:.3f},{:.3f}] arr=[{:.3f},{:.3f},{:.3f}]",
                  g_b2_zdiag_quads, LeeFl(p), LeeFl(p+4), LeeFl(p+8), LeeFl(s), LeeFl(s+4), LeeFl(0x820007D4u),
                  LeeFl(0x823EE7F0u), LeeFl(0x823EE7F4u), LeeFl(t+352), LeeFl(t+356), LeeFl(t+360),
                  LeeFl(t+368), LeeFl(t+372), LeeFl(t+376));
    }
  }
  __imp__sub_82096910(ctx, base);
}
DBZ3_HOOK(sub_820A52B8, dbz3eu_sub_820A4F10) {
  using namespace dbz3::escenarios;
  if (g_b2_zdiag_quads >= 0 && ctx.r7.u32 == 24 && ctx.r6.u32 >= 0x10000000u && ctx.r6.u32 <= 0xefffff00u) {
    static int lineas = 0;
    const uint32_t v = ctx.r6.u32;
    if (lineas < 60) {
      ++lineas;
      REXLOG_INFO("dbz3 B2 zdiag quad: recurso={} prim={} n={} [{:.2f},{:.2f},{:.2f}] [{:.2f},{:.2f},{:.2f}] [{:.2f},{:.2f},{:.2f}] [{:.2f},{:.2f},{:.2f}]",
                  g_b2_zdiag_quads, ctx.r4.u32, ctx.r5.u32, LeeFl(v), LeeFl(v+4), LeeFl(v+8), LeeFl(v+24), LeeFl(v+28), LeeFl(v+32),
                  LeeFl(v+48), LeeFl(v+52), LeeFl(v+56), LeeFl(v+72), LeeFl(v+76), LeeFl(v+80));
    }
  }
  if ((g_ciudad29_foto || g_ciudad29_en_billboard) && ctx.lr == 0x820A4C88u &&
      ctx.r4.u32 == 6 && ctx.r5.u32 == 2 && ctx.r7.u32 == 24 &&
      ctx.r6.u32 >= 0x10000000u && ctx.r6.u32 <= 0xefffff00u) {
    const uint32_t v = ctx.r6.u32;
    uint32_t xyz[4][3];
    if (g_ciudad29_en_billboard) {
      const auto& p = *g_ciudad29_proyeccion;
      // Cambio de base alrededor del ojo, perpendicular a la profundidad.
      for (unsigned j = 0; j < 4; ++j) {
        float x = p.tx, y = p.ty;
        for (unsigned k = 0; k < 3; ++k) {
          xyz[j][k] = REX_LOAD_U32(v+24*j+4*k);
          const float w = dbz3::b2vm::Float(xyz[j][k])+p.origen[k];
          x += p.derecha[k]*w;
          y += p.arriba[k]*w;
        }
        const float dx = (p.c-1.f)*x+p.s*y, dy = (p.c-1.f)*y-p.s*x;
        for (unsigned k = 0; k < 3; ++k)
          REX_STORE_U32(v+24*j+4*k, dbz3::b2vm::Bits(dbz3::b2vm::Float(xyz[j][k])+dx*p.derecha[k]+dy*p.arriba[k]));
      }
    }
    if (g_ciudad29_foto) REXLOG_INFO("sol9b2 ACE29 quad cuadro={} XYZ+12+UV [{:.5f},{:.5f},{:.7f},{:08X},{:.5f},{:.5f}] [{:.5f},{:.5f},{:.7f},{:08X},{:.5f},{:.5f}] [{:.5f},{:.5f},{:.7f},{:08X},{:.5f},{:.5f}] [{:.5f},{:.5f},{:.7f},{:08X},{:.5f},{:.5f}]",
                g_ciudad29_foto,
                LeeFl(v), LeeFl(v+4), LeeFl(v+8), REX_LOAD_U32(v+12), LeeFl(v+16), LeeFl(v+20),
                LeeFl(v+24), LeeFl(v+28), LeeFl(v+32), REX_LOAD_U32(v+36), LeeFl(v+40), LeeFl(v+44),
                LeeFl(v+48), LeeFl(v+52), LeeFl(v+56), REX_LOAD_U32(v+60), LeeFl(v+64), LeeFl(v+68),
                LeeFl(v+72), LeeFl(v+76), LeeFl(v+80), REX_LOAD_U32(v+84), LeeFl(v+88), LeeFl(v+92));
    if (g_ciudad29_en_billboard) {
      orig(ctx,base);
      for (unsigned j = 0; j < 4; ++j)
        for (unsigned k = 0; k < 3; ++k) REX_STORE_U32(v+24*j+4*k, xyz[j][k]);
      return;
    }
  }
  auto& lote = g_lote_d12;
  if (!lote.arena || ctx.lr != dbz3::GuestAddr(0x820A4C88u, 0x820A48E0u) ||
      ctx.r4.u32 != 6 || ctx.r7.u32 != 24 || ctx.r5.u32 < 2)
    return orig(ctx, base);
  const uint32_t vertices = ctx.r5.u32 + 2;
  const uint32_t src = ctx.r6.u32;
  const uint32_t cursor = REX_LOAD_U32(lote.arena + 8);
  const uint64_t fin = uint64_t(REX_LOAD_U32(lote.arena)) + REX_LOAD_U32(lote.arena + 4);
  if (vertices % 4 || vertices > kMaxCoposD12 * 4 || src != g_scratch_d12 ||
      uint64_t(src) + uint64_t(vertices) * 24 != cursor) return;
  const uint32_t copos = vertices / 4;
  if (uint64_t(cursor) + copos * 48 > fin) return;
  // Celda 1: guardar el abanico crudo y el estado que 820A4BA8 borra tras
  // el dibujo. Celda 2 en modo prueba: comparar lo emitido con lo guardado.
  if (lote.celda == 1 && ctx.r31.u32 == lote.sink) {
    g_cache_d12.assign(base + src, base + src + vertices * 24);
    lote.vertices = vertices;
    lote.f28 = REX_LOAD_U8(lote.sink + 28);
    lote.f32 = REX_LOAD_U32(lote.sink + 32);
    lote.c264 = REX_LOAD_U32(REX_LOAD_U32(dbz3::GA(0x82386260)) + 264);
  } else if (lote.celda == 2 && lote.comparada == 2) {
    lote.comparada = vertices == lote.vertices && g_cache_d12.size() == size_t(vertices) * 24 &&
                     !std::memcmp(base + src, g_cache_d12.data(), g_cache_d12.size());
  }
  // Mismo orden que TriangleFanToList del SDK, incluido el primer vértice.
  constexpr unsigned indices[] = {1, 2, 0, 2, 3, 0};
  // r4=6 es TRIANGLESTRIP en Xenos/D3D360 (5 = abanico): leído como abanico
  // falta el triángulo (1,3,centro) y el copo sale como un "comecocos".
  constexpr unsigned tira[] = {0, 1, 2, 2, 1, 3};
  const bool pal = REXCVAR_GET(dbz3_b2_nieve_copos_pal);
  // PAL 137430: cada copo es un sprite de pantalla (siempre de cara). HD
  // 82152190 lo arma con +-X/+-Y del mundo y de lado se ve como una raya.
  // La matriz de celda (8238A750) solo traslada (giro identidad, medido), así
  // que X/Y locales = mundo. Ejes de la cámara vigente del combate (gestor
  // +264/+260/+190: ojo +0, objetivo +16, como AplicarCamaraB2AntesDelDibujo).
  // El giro en el plano no importa: el copo es redondo.
  float der[3] = {}, arr[3] = {};
  bool cara = false;
  if (const uint32_t mgr = pal ? REX_LOAD_U32(kMgrPtr) : 0) {
    uint32_t p = REX_LOAD_U32(mgr + 0x264);
    if (p < 0x82000000u || p >= 0x83000000u) p = REX_LOAD_U32(mgr + 0x260);
    if (p < 0x82000000u || p >= 0x83000000u) p = mgr + 0x190;
    float f[3];
    for (unsigned k = 0; k < 3; ++k) f[k] = LeeFl(p + 16 + 4 * k) - LeeFl(p + 4 * k);
    der[0] = -f[2]; der[2] = f[0];  // f x (0,1,0)
    arr[0] = der[1] * f[2] - der[2] * f[1]; arr[1] = der[2] * f[0] - der[0] * f[2]; arr[2] = der[0] * f[1] - der[1] * f[0];
    cara = true;
    for (float* v : {der, arr}) {
      const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
      cara = cara && std::isfinite(n) && n > 1e-6f;
      if (cara) for (unsigned k = 0; k < 3; ++k) v[k] /= n;
    }
  }
  if (static std::atomic<int> diag{0}; cara && std::getenv("DBZ3_TEST_B2_COPO_DIAG") && diag.fetch_add(1) % 90 == 0)
    REXLOG_INFO("dbz3 B2 SNOW diag copo: guest={} der=({:.3f},{:.3f},{:.3f}) arr=({:.3f},{:.3f},{:.3f})",
                REX_LOAD_U32(0x8238D6B4), der[0], der[1], der[2], arr[0], arr[1], arr[2]);
  for (uint32_t i = copos; i-- > 0;) {
    if (cara) {
      const uint32_t q = src + i * 96;
      // El lote usa la misma base que el cursor y la copia del quad.
      // Leer XYZ una vez por vertice antes de expandir en el propio buffer.
      float c[3] = {}, xyz[4][3];
      for (uint32_t j = 0; j < 4; ++j) {
        for (unsigned k = 0; k < 3; ++k) {
          const uint32_t bits = REX_LOAD_U32(q + 24 * j + 4 * k);
          xyz[j][k] = std::bit_cast<float>(bits);
          c[k] += xyz[j][k] / 4;
        }
      }
      for (uint32_t j = 0; j < 4; ++j) {
        const float dx = xyz[j][0] - c[0], dy = xyz[j][1] - c[1];
        for (unsigned k = 0; k < 3; ++k)
          REX_STORE_U32(q + 24 * j + 4 * k, dbz3::b2vm::Bits(c[k] + dx * der[k] + dy * arr[k]));
      }
    }
    uint8_t quad[96];
    std::memcpy(quad, base + src + i * 96, sizeof(quad));
    uint8_t* dst = base + src + i * 144;
    if (pal) {
      // La tira empieza por tres vertices contiguos (0, 1, 2).
      std::memcpy(dst, quad, 72);
      for (uint32_t j = 3; j < 6; ++j)
        std::memcpy(dst + j * 24, quad + tira[j] * 24, 24);
    } else {
      for (uint32_t j = 0; j < 6; ++j)
        std::memcpy(dst + j * 24, quad + indices[j] * 24, 24);
    }
  }
  REX_STORE_U32(lote.arena + 8, cursor + copos * 48);
  // Limitar cada DrawPrimitiveUP inline (128 quads = 4608 dwords).
  PPCContext c = ctx;
  for (uint32_t i = 0; i < copos; i += 128) {
    c.r3 = ctx.r3; c.r4.u64 = 4; c.r5.u64 = 2 * std::min(128u, copos - i);
    c.r6.u64 = src + i * 144; c.r7.u64 = 24; c.lr = ctx.lr;
    orig(c, base);
    ++lote.dibujos;
  }
  lote.copos += copos;
}

// B2 PAL 0x213B20 -> 0x136430(..., 8, 0x48, 5): Cs*As + Cd.
// El emisor HD usa 0x44 (alfa normal); el RGB oscuro del copo resta fondo.
// Conservar geometria, textura y resto del estado HD; solo el draw D12.
DBZ3_HOOK(sub_82085890, dbz3eu_sub_82085890) {
  using namespace dbz3::escenarios;
  // ACE29 contiene tambien sprites. Solo al preparar los billboards US
  // observados en +308 (218060 PAL), despues del estado propio del emisor.
  const bool humo_pal = g_ciudad29_z_pal && uint32_t(ctx.lr) == 0x8215356Cu &&
                        ctx.r6.u32 == 6 && ctx.r7.u32 == 0x44 && ctx.r4.u32 == 0x826;
  const uint32_t test = humo_pal ? REX_LOAD_U32(0x82310688) : 0;
  const uint32_t mascara = humo_pal ? REX_LOAD_U32(0x82389414) : 0;
  if (humo_pal) {
    REX_STORE_U32(0x82310688, (test & ~0x70000u) | 0x50000u);
    REX_STORE_U32(0x82389414, 1);
  }
  if (g_ciudad29_foto) {
    REXLOG_INFO("sol9b2 ACE29 estado cuadro={} lr={:08X} tex={} mezcla={:X} flags={:X} ZMSK={} test={:08X} forzar_siempre={}",
                g_ciudad29_foto, uint32_t(ctx.lr), ctx.r6.u32, ctx.r7.u32, ctx.r4.u32,
                REX_LOAD_U32(0x82389414), REX_LOAD_U32(0x82310688), g_ciudad29_z_siempre);
    if (humo_pal)
      REXLOG_INFO("sol10b2 ACE29 Z PAL cuadro={} TEST={:08X} ZMSK={} antes={:08X}/{}",
                  g_ciudad29_foto, REX_LOAD_U32(0x82310688), REX_LOAD_U32(0x82389414),test,mascara);
  }
  if (humo_pal) {
    orig(ctx,base);
    REX_STORE_U32(0x82310688, test);
    REX_STORE_U32(0x82389414, mascara);
    return;
  }
  if (uint32_t(ctx.lr) == dbz3::GuestAddr(0x82152480u, 0x82152440u) &&
      ctx.r6.u32 == kTexNieveD12 && ctx.r7.u32 == 0x44 &&
      g_nieve_d12_base == base && g_nieve_d12_raiz && NieveD12Montada(base) &&
      REX_LOAD_U32(ctx.r19.u32 + 20) == g_nieve_d12_raiz + kTamRaizNieveD12) {
    ctx.r7.u64 = 0x48;
    if (!g_nieve_d12_dibujada && std::getenv("DBZ3_TEST_NIEVE_D12"))
      REXLOG_INFO("dbz3 B2 SNOW: dibujo zona {}, textura 8, mezcla 44 -> 48; {} semillas, {} celdas",
                  REX_LOAD_U32(kG + 64), REX_LOAD_U32(ctx.r19.u32 + 76), ctx.r23.u32);
    g_nieve_d12_dibujada = true;
    // PAL 213B20 pasa el color de la partícula (hijo+0x30 = 1,1,1,1) tal cual a
    // 136430 (vtype 0x1921: &0x20 -> RGB*128, A*128 = GS 1.0). HD 82152190
    // lo multiplica antes por el tinte del escenario (*823EE8A0 -> 820931B0)
    // si existe: copos grises. Usar siempre la rama sin tinte (8215243C).
    ctx.r5.u64 = ctx.r21.u32 + 48;
    auto& lote = g_lote_d12;
    lote.preparando = true;
    orig(ctx, base);
    lote.preparando = false;
    ++lote.celda;
    const bool comparar = lote.celda == 2 && lote.comparada == 2;
    if (lote.celda > 1 && !comparar && lote.vertices && lote.arena && lote.sink &&
        REX_LOAD_U32(lote.sink + 12) == g_scratch_d12 && REX_LOAD_U32(lote.arena + 8) == g_scratch_d12 &&
        !REX_LOAD_U32(lote.sink + 24)) {
      // Estado que dejaría el bucle de copos: datos, cursor de la arena,
      // contador/formato del objeto (820A4CB8/4D38/4DA0) y del contexto (82098000).
      std::memcpy(base + g_scratch_d12, g_cache_d12.data(), g_cache_d12.size());
      REX_STORE_U32(lote.arena + 8, g_scratch_d12 + uint32_t(g_cache_d12.size()));
      REX_STORE_U32(lote.sink + 24, lote.vertices);
      REX_STORE_U8(lote.sink + 28, lote.f28);
      REX_STORE_U32(lote.sink + 32, lote.f32);
      const uint32_t c = REX_LOAD_U32(dbz3::GA(0x82386260));
      REX_STORE_U32(c + 264, lote.c264);
      REX_STORE_U32(c + 268, lote.vertices);
      ctx.r31.u64 = ctx.r20.u64;  // 821525A8: lista vacía -> 82085B38 (End) dibuja
      ++lote.repuestas;
    }
    return;
  }
  orig(ctx, base);
}

// id_SE del registro r3 (sub_821221F8, con el mismo indice del combate).
DBZ3_HOOK_EU(sub_820C19B0) {
  ctx.r3.u64 = uint32_t(dbz3::escenarios::Traducir(base, dbz3::escenarios::SinSigno(int(ctx.r3.s32))));
  orig(ctx, base);
}

// solGP1: captura el contacto de la actualización del LUCHADOR, no consultas
// de cámara ni el aviso de fin de pelea. Parejas EU aún sin medir: solo US.
REX_HOOK_RAW(sub_82101CC8) {
  auto& m=dbz3::escenarios::g_b2_motor;
  const uint32_t argumento=ctx.r3.u32,retorno=uint32_t(ctx.lr);
  m.MedirActores1450("colision_contacto_antes",nullptr,argumento,retorno);
  const uint32_t antes = dbz3::escenarios::g_b2_actor_colision;
  dbz3::escenarios::B2ConsultarLanzamiento(ctx, base, ctx.r3.u32);
  dbz3::escenarios::g_b2_actor_colision =
      dbz3::escenarios::NieveB2Activa() && std::getenv("DBZ3_TEST_ESCENA_VOLCADO") ? ctx.r3.u32 : 0;
  __imp__sub_82101CC8(ctx, base);
  m.MedirActores1450("colision_contacto_despues",nullptr,argumento,retorno);
  dbz3::escenarios::g_b2_actor_colision = antes;
}
REX_HOOK_RAW(sub_820BC418) {
  const uint32_t actor = dbz3::escenarios::g_b2_actor_colision, tri = ctx.r7.u32;
  const uint32_t superficie = actor && tri >= 0x10000u ? REX_LOAD_U32(tri + 16) : ~0u;
  float producto = 0;
  if (actor && tri >= 0x10000u)
    for (unsigned k = 0; k < 3; ++k)
      producto += dbz3::escenarios::LeeFl(tri + 4*k) * dbz3::escenarios::LeeFl(actor + 208 + 4*k);
  __imp__sub_820BC418(ctx, base);
  if (actor && ctx.r3.s32 > 0 && producto < 0 && int8_t(REX_LOAD_U8(actor+8184)) != -1)
    dbz3::escenarios::B2ContactoReal(base, actor, superficie, ctx.r3.u32);
}
REX_HOOK_RAW(sub_820BD998) {
  if (!dbz3::escenarios::B2ActualizarFx(ctx, base)) __imp__sub_820BD998(ctx, base);
}
thread_local int g_b2_raiz_dibujo = -1;  // sonda DBZ3_TEST_B2_ZDIAG: raíz B2 que se está pintando
REX_HOOK_RAW(sub_820C8068) {
  auto& m=dbz3::escenarios::g_b2_motor;
  if(m.solar.Dibujar(ctx,base,m.activo))return;
  if(static const bool zdiag=std::getenv("DBZ3_TEST_B2_ZDIAG")!=nullptr;zdiag&&m.activo) {
    const uint32_t reg=REX_LOAD_U32(ctx.r3.u32+16);
    int id=-1;
    for(size_t i=0;i<m.fondo.raices.size();++i)if(m.fondo.raices[i].registro&&m.fondo.raices[i].registro==reg)id=int(i);
    if(id>=0) {
      // Descarte (DBZ3_TEST_B2_BLOQUE_ZMSK=N): la raíz N se pinta sin escribir Z.
      static const int sin_z=[]{const char* v=std::getenv("DBZ3_TEST_B2_BLOQUE_ZMSK");return v?std::atoi(v):-1;}();
      const uint32_t mascara=REX_LOAD_U32(0x82389414);
      if(id==sin_z)REX_STORE_U32(0x82389414,1);
      const int antes=g_b2_raiz_dibujo;g_b2_raiz_dibujo=id;
      if(!m.fondo.DibujarRobot(ctx,base,dbz3::escenarios::g_b2))__imp__sub_820C8068(ctx,base);
      g_b2_raiz_dibujo=antes;
      if(id==sin_z)REX_STORE_U32(0x82389414,mascara);
      return;
    }
  }
  if(!m.activo||!m.fondo.DibujarRobot(ctx,base,dbz3::escenarios::g_b2))
    __imp__sub_820C8068(ctx,base);
}
REX_HOOK_RAW(sub_820C7C68) {
  auto& m=dbz3::escenarios::g_b2_motor;
  if(m.solar.Paso(ctx,base))return;
  if(m.activo&&m.fondo.EsRobot(base,ctx.r3.u32))++m.fondo.robot_pasos;
  __imp__sub_820C7C68(ctx,base);
}
#include "escenarios_b2_robot_sonda.inl"
#include "escenarios_b2_actores_sonda.inl"
#include "escenarios_b2_ik.inl"   // eB2f: IK de suelo B2 (DBZ3_TEST_B2_IK_SUELO, apagado)
// Sonda (DBZ3_TEST_B2_ZDIAG): estado Z real de cada dibujo de un FX de Kami.
// 82094720 EU / 82094788 US arma el registro: +44 = ZTE, +48 = ZTST (0 NEVER,
// 1 ALWAYS, 2 GEQUAL, 3 GREATER, tal cual GS) desde TEST 0x82310688.
thread_local int g_b2_zdiag_recurso = -1;
// Agua de los escenarios de B2 (material 0xB6, canal UV 1). El original de HD toma el canal 1 como programa de
// contorno (byte 53) y el agua salia invisible. Aqui queda como textura normal con su desplazamiento c13
// (+136/+140). Velocidades por cuadro de 1ACDF0 (ELF PAL 372AE4): Templo V -0.012, Namek U y V +0.001.
static void B2AguaRegistro(uint8_t* base, uint32_t rec, uint32_t orden) {
  using namespace dbz3::escenarios;
  if ((g_activa < 0 && !g_b2_motor.activo) || !base[rec + 53]) return;
  if (static const bool ver = std::getenv("DBZ3_TEST_B2_AGUA") != nullptr; ver) {
    static std::array<uint32_t, 16> vistos{};
    static size_t n = 0;
    if (n < vistos.size() && std::find(vistos.begin(), vistos.begin() + n, orden) == vistos.begin() + n) {
      vistos[n++] = orden;
      REXLOG_INFO("dbz3 B2 agua: canal 1 orden={:08X} registro={:08X}", orden, REX_LOAD_U32(rec));
    }
  }
  // El registro ya no lleva el bit 0x80: se mira la orden. 0x700 = 0 la separa del contorno (0x200).
  if ((orden & 0x03C0077Fu) != 0x00400036u) return;
  static uint32_t cuadro = 0, entrada = 0;
  static float u = 0, v = 0;
  const uint32_t e = g_activa >= 0 ? g_altas[size_t(g_activa - kSerie)].entrada : 0, f = REX_LOAD_U32(dbz3::GA(0x8238D6B4));
  if (e != entrada) {
    entrada = e, cuadro = f, u = v = 0;
    REXLOG_INFO("dbz3 B2 agua: entrada {} como textura con desplazamiento", e);
  }
  if (f != cuadro) {
    const float dt = float(std::min(f - cuadro, 4u));
    cuadro = f;
    if (e == 5003 && (u += .001f * dt) > 1) u = 0;
    if (e == 5003 && (v += .001f * dt) > 1) v = 0;
    if (e == 5002 && (v -= .012f * dt) < 0) v = 1;   // PAL reinicia en 1, no conserva el resto
  }
  const bool escena = g_b2_motor.activo && g_b2.grupo == 2;
  base[rec + 53] = 0;
  REX_STORE_U32(rec + 136, dbz3::b2vm::Bits(escena ? 0 : u));
  REX_STORE_U32(rec + 140, dbz3::b2vm::Bits(escena ? g_b2_motor.agua.fase : v));
}
DBZ3_HOOK(sub_82094788, dbz3eu_sub_82094720) {
  const uint32_t rec = ctx.r3.u32, lr = uint32_t(ctx.lr), orden = ctx.r4.u32;
  orig(ctx, base);
  B2AguaRegistro(base, rec, orden);
  // Orden real de los dibujos del cuadro 120 (¿el bloque translúcido va antes o después del polvo?).
  if (static const bool zorden = std::getenv("DBZ3_TEST_B2_ZDIAG") != nullptr; zorden) {
    const auto& m = dbz3::escenarios::g_b2_motor;
    static int n = 0;
    if (m.activo && m.escena && m.escena->reloj.cuadro == 120.f && n < 800)
      REXLOG_INFO("dbz3 B2 zorden: n={} lr={:08X} TEST={:08X} ZMSK={} recurso={} raiz={} flags={:08X} sesgo={}/{:.6g}/{:.6g} f145={} f148={:.6g}", n++, lr,
                  REX_LOAD_U32(0x82310688), REX_LOAD_U32(0x82389414), g_b2_zdiag_recurso, g_b2_raiz_dibujo,
                  REX_LOAD_U32(rec), base[rec + 132], dbz3::escenarios::LeeFl(rec + 136), dbz3::escenarios::LeeFl(rec + 140),
                  base[rec + 145], dbz3::escenarios::LeeFl(rec + 148));
  }
  if (g_b2_zdiag_recurso < 0) return;
  // Descarte (DBZ3_TEST_B2_POLVO_SINZ): el polvo ignora la prueba Z. Si así se ve sobre el
  // bloque, lo tapa la Z; si sigue tapado, es el orden de pintado.
  if (static const bool sinz = std::getenv("DBZ3_TEST_B2_POLVO_SINZ") != nullptr; sinz) REX_STORE_U32(rec + 48, 1);
  static std::set<uint64_t> vistos;
  const uint32_t test = REX_LOAD_U32(0x82310688);
  const uint64_t k = (uint64_t(g_b2_zdiag_recurso) << 40) ^ (uint64_t(test) << 8) ^
                     base[rec + 44] ^ (uint64_t(REX_LOAD_U32(rec + 48)) << 4) ^ (uint64_t(base[rec + 32]) << 36) ^
                     (uint64_t(REX_LOAD_U32(0x82389414)) << 38);
  if (vistos.size() < 64 && vistos.insert(k).second)
    REXLOG_INFO("dbz3 B2 zdiag: recurso={} TEST={:08X} ZTE={} ZTST={} ZMSK={} ATE={} flags={:08X}", g_b2_zdiag_recurso, test,
                base[rec + 44], REX_LOAD_U32(rec + 48), REX_LOAD_U32(0x82389414), base[rec + 32], REX_LOAD_U32(rec));
}
REX_HOOK_RAW(sub_820BEDE0) {
  using namespace dbz3::escenarios;
  auto& motor=dbz3::escenarios::g_b2_motor;
  if(motor.activo) {
    auto& fondo=motor.fondo;
    const uint32_t t=ctx.r3.u32;
    if(const auto it=fondo.tareas_fx.find(t);it!=fondo.tareas_fx.end()) {
      // Descarte de la raya superior. Solo el dibujo ACE, nunca el avance ni
      // la nevada ambiental. Las fotos vecinas conservan todos los pases.
      // EstadoFoto prepara la captura f cuando el reloj ya alcanzo f+1.
      if(fondo.grupo_fx==7&&motor.foto_pendiente&&motor.foto_i<motor.fotos.size()&&
         motor.fotos[motor.foto_i]==300&&REXCVAR_GET(dbz3_b2_nieve_sonda_300)&&
         REX_LOAD_U32(t+56)==it->second.fx) {
        REXLOG_INFO("dbz3 B2 Nieve sonda 300: omitido dibujo ACE {} raiz {}",it->second.recurso,it->second.raiz);
        return;
      }
      ++fondo.dibujos_fx;
      static const bool zdiag=std::getenv("DBZ3_TEST_B2_ZDIAG")!=nullptr;
      if(zdiag&&(fondo.grupo_fx==2||fondo.grupo_fx==7)) {
        // Cuadro 120: esquinas de los quads del FX (820A52B8), para ver si miran a la cámara.
        const bool quads=motor.escena&&motor.escena->reloj.cuadro==120.f;
        if(quads)g_b2_zdiag_quads=int(it->second.recurso);
        g_b2_zdiag_recurso=int(it->second.recurso);__imp__sub_820BEDE0(ctx,base);g_b2_zdiag_recurso=-1;
        g_b2_zdiag_quads=-1;return;
      }
      // Ablación: aislar el aporte visual de ACE29 sin cambiar su simulación.
      static const bool sin_ace29=[] { const char* v=std::getenv("DBZ3_TEST_B2_CIUDAD_SIN_ACE29"); return v&&std::strcmp(v,"1")==0; }();
      if(fondo.grupo_fx==8&&it->second.recurso==29&&REX_LOAD_U32(t+56)==it->second.fx) {
        if(sin_ace29)return;
        static const bool sonda = [] { const char* v = std::getenv("DBZ3_TEST_B2_CIUDAD_QUADS"); return v && std::strcmp(v, "1") == 0; }();
         static const bool z_siempre = [] { const char* v = std::getenv("DBZ3_TEST_B2_CIUDAD_Z_SIEMPRE"); return v && std::strcmp(v, "1") == 0; }();
         const bool z_pal = !z_siempre && REXCVAR_GET(dbz3_b2_ciudad_ace29_z_pal);
         // B2-26: Z de escena justo antes del primer dibujo de ACE29 (SDK, DBZ3_SONDA_Z_DIR).
         static const bool sonda_z = [] { const char* v = std::getenv("DBZ3_TEST_B2_CIUDAD_SONDA_Z"); return v && std::strcmp(v, "1") == 0; }();
         const bool vista_pal = REXCVAR_GET(dbz3_b2_ciudad_ace29_vista_pal);
         if(motor.escena && REXCVAR_GET(dbz3_b2_transicion_ciudad) && REXCVAR_GET(dbz3_b2_ciudad_avance_pal) &&
             (sonda || z_siempre || z_pal || sonda_z || vista_pal)) {
           const float f = motor.escena->reloj.cuadro;
           const int anterior = g_ciudad29_foto;
           const bool z_anterior = g_ciudad29_z_siempre;
           const bool z_pal_anterior = g_ciudad29_z_pal;
           const uint32_t test_anterior = z_siempre ? REX_LOAD_U32(0x82310688) : 0;
           // OPUS-B2T3: DBZ3_TEST_B2_CIUDAD_SONDA_CUADRO=N anade un cuadro (308 = t de camara 150 del estado PAL 17891).
           static const int cuadro_extra = [] { const char* v = std::getenv("DBZ3_TEST_B2_CIUDAD_SONDA_CUADRO"); return v ? std::atoi(v) : -1; }();
           const bool cuadro_sonda = f == 120 || f == 300 || f == float(cuadro_extra);
           g_ciudad29_foto = sonda && cuadro_sonda ? int(f) : 0;
           g_ciudad29_z_siempre = z_siempre;
           g_ciudad29_z_pal = z_pal;
           if (g_ciudad29_foto) {
             SondaCiudadMatriz(base, "HD cam+260", REX_LOAD_U32(motor.mgr+0x260), 4);
             SondaCiudadMatriz(base, "HD cam+264", REX_LOAD_U32(motor.mgr+0x264), 4);
             SondaCiudadMatriz(base, "HD cam+60", motor.mgr+0x60, 4);
             REXLOG_INFO("sol9b2 ACE29 matriz cuadro={} xyz=[{:.6f},{:.6f},{:.6f}] [{:.6f},{:.6f},{:.6f}] [{:.6f},{:.6f},{:.6f}] [{:.6f},{:.6f},{:.6f}] tinte={:08X}",
                        g_ciudad29_foto, LeeFl(t+64), LeeFl(t+68), LeeFl(t+72), LeeFl(t+80), LeeFl(t+84), LeeFl(t+88),
                        LeeFl(t+96), LeeFl(t+100), LeeFl(t+104), LeeFl(t+112), LeeFl(t+116), LeeFl(t+120), REX_LOAD_U32(0x823EE8A0));
            // 8214F9D8: lista y tablas de dispatch por clase. No seguir nodos más allá del emisor.
            uint32_t n = REX_LOAD_U32(it->second.fx + 48);
            for (unsigned i = 0; i < 16 && n >= 0x10000u && n <= 0xefffff00u; ++i) {
              const uint32_t p = REX_LOAD_U32(n + 8);
              if (p < 0x10000u || p > 0xefffff00u) break;
              const uint32_t d = REX_LOAD_U32(p + 20);
              if (d < 0x10000u || d > 0xefffff00u) break;
              const uint32_t tipo = REX_LOAD_U32(d + 4);
              const uint32_t tabla = tipo >> 16 == 2 ? 0x8234D8A8u : tipo >> 16 == 1 ? 0x8234D838u : 0u;
              const uint32_t callback = tabla && (tipo & 0xFFFF) < 7 ? REX_LOAD_U32(tabla + 16 * (tipo & 0xFFFF)) : 0u;
              REXLOG_INFO("sol9b2 ACE29 nodo cuadro={} tipo={:08X} flags={:08X} callback={:08X} particulas={}",
                          g_ciudad29_foto, tipo, REX_LOAD_U32(d + 8), callback, REX_LOAD_U32(p + 76));
              // OPUS-B2T4: particulas del nodo (como PAL FUN_00218060: lista p+0x3C hasta p+0x44, posicion +0x10, velocidad +0x20)
              for (uint32_t q = REX_LOAD_U32(p + 0x3C), k = 0; q != p + 0x44 && q >= 0x10000u && q <= 0xefffff00u && k < 16;
                   q = REX_LOAD_U32(q), ++k)
                REXLOG_INFO("sol9b2 ACE29 part cuadro={} pos=({:.2f},{:.2f},{:.2f}) v=({:.2f},{:.2f},{:.2f}) tam={:.2f}*{:.2f}", g_ciudad29_foto,
                            LeeFl(q + 16), LeeFl(q + 20), LeeFl(q + 24), LeeFl(q + 32), LeeFl(q + 36), LeeFl(q + 40),
                            LeeFl(q + 80), LeeFl(q + 84));
              n = REX_LOAD_U32(n);
            }
          }
          // Ablación, no regla PAL de ACE29: un fallo de Z puede ocultar los
          // quads. Conserva el resto de bits y la máscara de escritura.
           // 821532C8 preserva TEST cuando el descriptor tiene el bit 24;
           // 82085538 almacena el modo 1 en 0x20000 (ALWAYS).
           if (z_siempre) REX_STORE_U32(0x82310688, (test_anterior & ~0x60000u) | 0x20000u);
            const bool marca_z = sonda_z && cuadro_sonda;
            const uint32_t sp = ctx.r1.u32;
            if (marca_z) B2ConstantePS(ctx, base, sp, 240, f, 0, 0, 4343.f);
            {
              const float giro = motor.escena->giro_camara;
              bool ajustar = vista_pal && motor.escena->camara >= 0 && std::isfinite(giro) && giro != 0.f &&
                             REX_LOAD_U32(kMgrPtr) == motor.mgr;
              const uint32_t v = motor.mgr+0x60;
              ProyeccionCiudad29 proy{};
              if (ajustar) {
                proy.c=std::cos(2.f*giro); proy.s=std::sin(2.f*giro);
                proy.tx=LeeFl(v+48); proy.ty=LeeFl(v+52);
                ajustar = std::isfinite(proy.tx) && std::isfinite(proy.ty);
                for (unsigned i = 0; i < 3; ++i) {
                  proy.origen[i]=LeeFl(t+112+4*i);
                  proy.derecha[i]=LeeFl(v+16*i); proy.arriba[i]=LeeFl(v+16*i+4);
                  ajustar &= std::isfinite(proy.origen[i]) && std::isfinite(proy.derecha[i]) && std::isfinite(proy.arriba[i]);
                  for (unsigned j = 0; j < 3; ++j) ajustar &= LeeFl(t+64+16*i+4*j) == (i==j ? 1.f : 0.f);
                }
              }
              const auto* anterior = g_ciudad29_proyeccion;
              g_ciudad29_proyeccion = ajustar ? &proy : nullptr;
              VistaCiudad29 vista(base, ajustar ? v : 0u, giro);
              if (ajustar && g_ciudad29_foto) SondaCiudadMatriz(base, "HD ACE29 vista corregida", v, 4);
              __imp__sub_820BEDE0(ctx,base);
              g_ciudad29_proyeccion = anterior;
            }
           if (marca_z) B2ConstantePS(ctx, base, sp, 240, 0, 0, 0, 0);
           if (z_siempre) REX_STORE_U32(0x82310688, test_anterior);
           g_ciudad29_foto = anterior;
           g_ciudad29_z_siempre = z_anterior;
           g_ciudad29_z_pal = z_pal_anterior;
          return;
        }
      }
    }
  }
  __imp__sub_820BEDE0(ctx,base);
}
REX_HOOK_RAW(sub_820BD328) {
  __imp__sub_820BD328(ctx,base);
  auto& m=dbz3::escenarios::g_b2_motor;
  m.solar.Publicar(ctx,base,m.activo);
  dbz3::escenarios::g_b2_motor.DibujarPantallas(ctx,base);
}

// ---------------------------------------------------------------------------------------------------
// SIN CAMBIO DE ZONA EN LAS ALTAS (frente 05, 2026-10-18). El "cambio de zona" del motor es cambiar el
// objeto activo del escenario cargado: G = 0x823A3D80 lleva el indice en G+0x40 (clima.cpp lo llama
// variante; su array de 36 B por objeto esta en G+0x34/0x38) y de el salen tambien la luz y la niebla
// del registro (record + 0x1C + variante*32, sub_820C2058). El UNICO escritor de G+0x40 de todo el
// juego es sub_820CC6C0 (generated/dbz3_recomp.30.cpp:4111; gemelo EU dbz3eu_sub_820CC650):
//   - lee n_obj = *(*(G+0x20)+4), el numero de objetos del #ZDD del escenario (sub_820C26E0 guarda
//     el #ZDD en G+0x20; n_obj va en +4 y la lista de objetos en +0x20: sub_820C30A0 lo arma en G+0x34);
//   - si n_obj <= 1 no hace nada y devuelve 1; si hay mas de uno, reproduce su suceso (sub_820BD028,
//     sub_820BDEE0, sub_8214F938(0x2000000,1)) e invierte G+0x40 (xori 1) y regenera el escenario
//     (sub_820C13A8: funcion de tema del registro o sub_820C11B0/1228/12A0/1320/BFC28).
// En las altas de mod, el registro anfitrion (16, R&R BASE) tiene los GRUPOS a cero (Activar, arriba):
// tras el cambio, luz y niebla salen del grupo 0 y el escenario pasa a su segundo objeto, que en los
// B2 convertidos de los grupos con zona (0, 4, 7 y 8) es la zona B de B2 sin preparar (sus raices se
// quitaron y sus camaras de suceso tambien). Eso es el "cambia de zona y se ve mal" del usuario:
//   - los bins convertidos de esos grupos conservan n_obj = 2 (medido: Base B2, B2 grupo 4, Montanas
//     nevadas y Ciudad B2 con #ZDD+4 = 2; B2 grupo 2 y el donante 44, con 1): es el mismo criterio con
//     el que el guion de B2 pide su cambio de zona, y el motivo de que el suceso pueda saltar;
//   - en R&R BASE nativo (n_obj = 1) y en las altas de un solo objeto el motor ya se niega solo.
// Con un alta activa no se deja cambiar: es EXACTAMENTE el camino del original con n_obj < 2 (no toca
// nada y devuelve 1). Los escenarios de serie no cambian: sin alta el gancho llama al original.
// ---------------------------------------------------------------------------------------------------
DBZ3_HOOK(sub_820CC6C0, dbz3eu_sub_820CC650) {
  if (dbz3::escenarios::g_zona_motor) return orig(ctx, base);
  if (dbz3::escenarios::AltaActiva()) {
    const uint32_t zdd = REX_LOAD_U32(dbz3::escenarios::kG + 32);
    const uint32_t n_obj = zdd ? REX_LOAD_U32(zdd + 4) : 0;
    {
      static std::atomic<int> k{0};
      if (k.fetch_add(1) < 10) REXLOG_INFO("dbz3 escenarios: el guion pide cambio de zona en un alta (lr=0x{:08X}, n_obj={})", uint32_t(ctx.lr), n_obj);
    }
    if (n_obj > 1) {
      static std::atomic<int> avisos{0};
      if (avisos.fetch_add(1) < 8)
        REXLOG_INFO("dbz3 escenarios: cambio de zona bloqueado en un alta (registro {}): el #ZDD tiene {} "
                    "objetos; se queda en la zona 0", dbz3::escenarios::kAnfitrion, n_obj);
    }
    ctx.r3.u64 = 1;
    return;
  }
  orig(ctx, base);
}

// ---------------------------------------------------------------------------------------------------
// SONDA (DBZ3_SONDA_ESCENARIO=1): tras reubicar el #ZDD (sub_820CBC90) comprueba que los registros de
// colision rec20/rec30 de cada objeto (obj+0xAC/+0xB0/+0xB4/+0xB8) caen dentro de su modelo #AWO:
// campo 7 = el modelo, 4 = cabecera del bloque de colision [FFFFFFFF ...], 3 = [4, nodos, ...].
// Es la medida que separo el arreglo del cuelgue de B2 (punteros PS2 sin traducir, sub_820CB0A0).
// ---------------------------------------------------------------------------------------------------
REXCVAR_DEFINE_BOOL(dbz3_escenarios_guardas, true, "DBZ3/Dev",
                    "Redes de seguridad de los escenarios convertidos (camara sin clip, nombre NULL, objeto sin casillas); apagar solo para probar la raiz");
// X1esc 23/10: red de seguridad del cierre en combates largos de los B2 convertidos (lectura de guest 0x14, lr 0x820F4680):
// la actualizacion de camara lee *(*(cam+52)+20) y el clip (+52) es nulo cuando el escenario no tiene el recurso pedido.
// Sin clip se salta esa actualizacion (la raiz se arregla en el conversor). EU: gemelo por tools/eu_map.py.
DBZ3_HOOK_EU(sub_820F4678) {
  // 24/10 CAM (issue #52, logs 1.5.5.0/1.5.5.1): el original solo lee el clip (+52) con cam+32 == 1 y cam+36 == 7 (camara
  // por clip). En el resto de modos +52 nulo es normal (la camara de combate de serie lo tiene asi): saltar la actualizacion
  // dejaba la camara fija tras la presentacion y loca en los agarres. Ahora en los escenarios de serie no se toca nada (camara
  // 100 % original); en los convertidos solo se salta el caso en que el original leeria 0+20 y cerraria el juego.
  const uint32_t cam = ctx.r3.u32;
  dbz3::escenarios::CamInicioAplicar();   // CAM-INICIO: no hace nada sin la cvar ni en escenarios de serie
  if (static const bool traza = std::getenv("DBZ3_TEST_CAM_TRAZA") != nullptr; traza && cam) {   // CAM: medir los modos
    static std::atomic<int> t{0};
    if (t.fetch_add(1) < 200)
      REXLOG_INFO("dbz3 cam: sub_820F4678 lr=0x{:08X} +32={} +36={} +48=0x{:X} +52=0x{:08X} +56={}", uint32_t(ctx.lr),
                  REX_LOAD_U32(cam + 32), REX_LOAD_U32(cam + 36), REX_LOAD_U32(cam + 48), REX_LOAD_U32(cam + 52), REX_LOAD_U32(cam + 56));
  }
  if (dbz3::escenarios::AltaActiva() && cam && !REX_LOAD_U32(cam + 52) && REX_LOAD_U32(cam + 32) == 1 && REX_LOAD_U32(cam + 36) == 7) {
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 5) REXLOG_INFO("dbz3 escenarios: camara de clip sin clip (+52 nulo, modo 7) en un escenario convertido");
    if (REXCVAR_GET(dbz3_escenarios_guardas)) return;
  }
  orig(ctx, base);
}

// X1esc 23/10: cierre 'read of guest 0x1, lr 0x8208DF10' (ya en el exe anterior a esta noche): sub_8208DEE0 compara 3 letras
// del nombre r3+1 con una cadena y le llega r3 = NULL. Se registra quien la llama (lr) y, sin nombre, se responde 'no coincide'.
DBZ3_HOOK_EU(sub_8208DEE0) {
  if (!ctx.r3.u32 && REXCVAR_GET(dbz3_escenarios_guardas)) {
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 20)
      REXLOG_INFO("dbz3 escenarios: sub_8208DEE0 con nombre NULL (llamador lr=0x{:08X} r4=0x{:08X} alta={})", uint32_t(ctx.lr),
                  ctx.r4.u32, dbz3::escenarios::AltaActiva() ? 1 : 0);
    const uint32_t tab = REX_LOAD_U32(dbz3::GA(0x823A3D80) + 44);
    if (tab && n.load() < 6) {
      const uint32_t cnt = REX_LOAD_U32(tab + 16), arr = REX_LOAD_U32(tab + 20);
      REXLOG_INFO("dbz3 escenarios:   tabla G+44=0x{:08X} n={} arr=0x{:08X} [124]={:08X} {:08X} [125]={:08X} {:08X}", tab, cnt, arr,
                  arr ? REX_LOAD_U32(arr + 124 * 16) : 0, arr ? REX_LOAD_U32(arr + 124 * 16 + 4) : 0,
                  arr ? REX_LOAD_U32(arr + 125 * 16) : 0, arr ? REX_LOAD_U32(arr + 125 * 16 + 4) : 0);
    }
    ctx.r3.s64 = 0;
    return;
  }
  orig(ctx, base);
}

// X1esc 23/10: builtin de script sub_820CCAF8 (arg0 = tipo) crea el objeto de sub_820BFA20 con las casillas 124, 125 y 110+tipo del
// registro de 641 casillas. El registro del donante 44 las trae vacias (los nativos 50 y 60 si las tienen): sin ellas el juego cierra
// (sub_8208DEE0 con nombre NULL, lr 0x8208DF10). Se registra la llamada y, si faltan las casillas, no se crea el objeto.
DBZ3_HOOK_EU(sub_820CCAF8) {
  const uint32_t args = REX_LOAD_U32(ctx.r4.u32 + 44);
  const uint32_t tipo = args ? REX_LOAD_U32(args) : 0;
  const uint32_t tab = REX_LOAD_U32(dbz3::GA(0x823A3D80) + 44), arr = tab ? REX_LOAD_U32(tab + 20) : 0;
  auto slot = [&](uint32_t i) { return arr ? REX_LOAD_U32(arr + i * 16) : 0u; };
  const bool falta = !slot(124) || !slot(125) || !slot(110 + tipo);
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 30)
    REXLOG_INFO("dbz3 escenarios: builtin crear-objeto(820CCAF8) tipo={} casillas 124={:08X} 125={:08X} 110+t={:08X} falta={}", tipo,
                slot(124), slot(125), slot(110 + tipo), falta ? 1 : 0);   // sin filtro de alta: tambien los nativos
  if (falta && dbz3::escenarios::AltaActiva() && REXCVAR_GET(dbz3_escenarios_guardas)) {
    ctx.r3.s64 = 1;
    return;
  }
  orig(ctx, base);
}

// X1esc 23/10: Base B2, cambio de zona con un bin viejo (raices de la zona B quitadas): sub_82090820 recibe r3 = 0x290 (campo +0x290
// de un indice de hueso fuera de la tabla). Red de seguridad: se registra el llamador y no se dibuja ese nodo.
DBZ3_HOOK_EU(sub_82090820) {
  if (ctx.r3.u32 < 0x10000u) {
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 6)
      REXLOG_INFO("dbz3 escenarios: sub_82090820 con r3=0x{:X} (objeto nulo) llamador lr=0x{:08X} r1=0x{:08X}", ctx.r3.u32, uint32_t(ctx.lr), ctx.r1.u32);
    if (REXCVAR_GET(dbz3_escenarios_guardas)) { ctx.r3.s64 = 0; return; }
  }
  orig(ctx, base);
}

// ESC 24/10: cierre al empezar el combate en B2 GRUPO 1 ("read of guest 0x0081F8E8", lr 0x8208E5AC). El dibujo de un modelo AWO
// (sub_8208F3A0 -> sub_8208E518) lleva una lista por hueso en obj+8 (pares de 8 B; word0 = linea de ejes a dibujar, -1 = hueso oculto).
// Medido: en el AWO de 9 huesos de la geometria 5001 (array_am = 1, solo la linea 0) el juego pone 0x13 en los huesos 1..8 a los pocos
// segundos; sub_8208E518 indexa axes[0x13] (fuera del array, cae en el #ACM vecino), toma como "hueso" datos de camara y lee un puntero
// sin traducir (+52 = 0x0081F8E4). Solo en escenarios convertidos se limita la linea a la ultima que tiene el modelo (como lo haria el
// original con un modelo de una sola linea); los modelos de serie no se tocan.
DBZ3_HOOK_EU(sub_8208F3A0) {
  const uint32_t obj = ctx.r3.u32;
  if (dbz3::escenarios::AltaActiva() && obj && REXCVAR_GET(dbz3_escenarios_guardas)) {
    const uint32_t awo = REX_LOAD_U32(obj);
    const uint32_t bones = awo ? REX_LOAD_U32(awo + 16) : 0, lineas = awo ? REX_LOAD_U32(awo + 32) : 0;
    if (lineas && lineas < 16 && bones && bones < 512) {
      for (uint32_t i = 0; i < bones; ++i) {
        const uint32_t a = obj + 8 + 8 * i, v = REX_LOAD_U32(a);
        if (v != 0xFFFFFFFFu && v >= lineas) {
          static std::atomic<int> n{0};
          if (n.fetch_add(1) < 6)
            REXLOG_INFO("dbz3 escenarios: linea {} fuera del modelo (hueso {} de {}, {} linea/s): se usa la {}", v, i, bones, lineas, lineas - 1);
          REX_STORE_U32(a, lineas - 1);
        }
      }
    }
  }
  if (!dbz3::suelo_iw::DibujarRejillaNativa(ctx, base, orig)) orig(ctx, base);
}

// ESC 24/10: transicion de escenario (builtin sub_820CC870 -> sub_820C1908 crea la tarea sub_820C1418). El guion del donante la llama
// en pareja (tipo 1 = a negro, tipo 2 = de vuelta, ~3 s despues) tras un agarre contra el muro; la tarea pone la camara en modo 7 con el
// clip de mgr+564 (pista = tipo) y la deja ~5 s. Medido (alta 20, B2 grupo 4, 4 de 7 pasadas con agarres): el clip es el del donante y
// en la geometria convertida solo enseña terreno ("la camara mira el suelo"). En los escenarios convertidos el cambio de zona lo hace
// PasarZonaB (no el guion), asi que la transicion no tiene nada que tapar: se devuelve 1 (hecho) sin crear la tarea. Los de serie no se tocan.
DBZ3_HOOK_EU(sub_820CC870) {
  if (dbz3::escenarios::AltaActiva()) {
    // solIWX 3/11: la presentacion tambien usa esta tarea para pasar a los
    // clips 1/2. Bloquearla deja el clip 0 saturado (Base B2: cuadros 261..680).
    // En estado 1 se respeta el guion; la guarda de la pelea sigue igual.
    const uint32_t gestor = REX_LOAD_U32(dbz3::escenarios::kMgrPtr);
    if (gestor && REX_LOAD_U32(gestor + dbz3::escenarios::kEstadoCombate) == 1)
      return orig(ctx, base);
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 20) {
      const uint32_t a = REX_LOAD_U32(ctx.r4.u32 + 44);
      REXLOG_INFO("dbz3 escenarios: builtin transicion(820CC870) lr=0x{:08X} args@0x{:08X}: {} {} {:08X}", uint32_t(ctx.lr), a,
                  a ? int32_t(REX_LOAD_U32(a)) : 0, a ? int32_t(REX_LOAD_U32(a + 4)) : 0, a ? REX_LOAD_U32(a + 8) : 0);
    }
    if (std::getenv("DBZ3_TEST_ESC_SIN_GUARDA_TRANSICION") == nullptr && REXCVAR_GET(dbz3_escenarios_guardas)) {
      ctx.r3.s64 = 1;   // builtin hecho (el original devuelve 1): sin tarea, sin camara de clip
      return;
    }
  }
  orig(ctx, base);
}
// X1esc 23/10: busqueda de recurso de camara (tipo/id) sub_820CF580; sonda de resultados nulos en altas.
DBZ3_HOOK_EU(sub_820CF580) {
  if (dbz3::ports::RecursoAmpliado(ctx, base)) return;   // BSP de mas de 64 recursos (tecnicas_ext.inl)
  const uint32_t r3 = ctx.r3.u32, tipo = ctx.r4.u32, id = ctx.r5.u32;
  orig(ctx, base);
  if (dbz3::escenarios::AltaActiva()) {
    static std::atomic<int> n{0};
    if (ctx.r3.u32 == 0 && n.fetch_add(1) < 40)
      REXLOG_INFO("dbz3 escenarios: RECURSO_CAMARA nulo tipo={} id={} base=0x{:08X}", tipo, int32_t(id), r3);
  }
}

DBZ3_HOOK_EU(sub_820CBC90) {
  const uint32_t zdd = ctx.r3.u32;
  dbz3::escenarios::HorizonteNieveB2(base, zdd);
  orig(ctx, base);
  static const bool sonda = std::getenv("DBZ3_SONDA_ESCENARIO") != nullptr;
  if (!sonda) return;
  auto guest = [](uint32_t p) { return p >= 0x40000000u && p < 0x50000000u; };
  const uint32_t n = REX_LOAD_U32(zdd + 4), lista = REX_LOAD_U32(zdd + 32);
  int ok = 0, mal = 0;
  for (uint32_t k = 0; k < n && guest(lista); ++k) {
    const uint32_t ob = REX_LOAD_U32(lista + 4 * k);
    if (!guest(ob)) continue;
    const uint32_t arr[4][3] = {{0xAC, 0x94, 5}, {0xB0, 0x98, 8}, {0xB4, 0x9C, 5}, {0xB8, 0xA0, 8}};
    for (const auto& a : arr) {
      const uint32_t p = REX_LOAD_U32(ob + a[0]), c = REX_LOAD_U32(ob + a[1]);
      const uint32_t tam = a[2] == 5 ? 0x20 : 0x30, campos = a[2];
      for (uint32_t r = 0; r < c && guest(p); ++r) {
        const uint32_t e = p + r * tam;
        uint32_t f[8];
        for (uint32_t j = 0; j < campos; ++j) f[j] = REX_LOAD_U32(e + 4 * j);
        const uint32_t mdl = f[campos - 1], cab = f[campos - 4], f3 = f[campos - 5];
        bool bien = guest(mdl) && REX_LOAD_U8(mdl + 1) == 'A' && REX_LOAD_U8(mdl + 2) == 'W' &&
                    REX_LOAD_U8(mdl + 3) == 'O' && guest(cab) && guest(f3);
        for (uint32_t j = 0; bien && j < campos; ++j) bien = f[j] >= mdl && f[j] - mdl < 0x400000u;
        bien = bien && REX_LOAD_U32(cab) == 0xFFFFFFFFu && REX_LOAD_U32(f3) == 4;
        if (bien) {
          ++ok;
        } else if (mal++ < 4) {
          REXLOG_WARN("dbz3 sonda escenario: obj {} +0x{:X}[{}] MAL: {:08X} {:08X} {:08X} {:08X} {:08X} {:08X} {:08X} {:08X}",
                      k, a[0], r, f[0], f[1], f[2], f[3], f[4], campos > 5 ? f[5] : 0, campos > 6 ? f[6] : 0,
                      campos > 7 ? f[7] : 0);
        }
      }
    }
  }
  REXLOG_INFO("dbz3 sonda escenario: #ZDD 0x{:08X}: {} registros de colision dentro de su modelo, {} fuera", zdd, ok,
              mal);
}

#include "escenarios_selector.inl"

// ---------------------------------------------------------------------------------------------------
// RING OUT CON ZONA B (frente 07, mod opcional dbz3_escenarios_zonas_b). En el original de B2, al caer un
// luchador por el borde el guion del escenario llama a FUN_001b95b0 (opcode 0x80 'call_ext', indice 0x40):
// recarga el escenario con la otra variante (la zona B) sin tocar el combate. En B3 ese aviso lo pone el
// juego en mgr+35569 (hueco del ganador + 1) y lo consumen las funciones de fin del combate (motivo 4).
// El gancho va en sub_82114910: comprueba mgr+35569 y los estados de combate (3/4/5/8) al entrar; con la
// cvar activada y una zona B en el alta cargada, el aviso se consume (el combate sigue) y se recarga el
// escenario del combate con el bin de la zona B (cuyo objeto 0 es la otra zona y cuyas camaras del objeto
// 0 son las de la transicion de B2). Con la cvar en false (por defecto) el ring out acaba el combate como
// siempre. [H] que sub_82114910 corra en el fotograma del ring out: lee el aviso y los estados de pelea
// (generated/dbz3_recomp.42.cpp:8277-8318) y la llama el flujo del combate (sub_8210E700).
// ---------------------------------------------------------------------------------------------------
// El gancho de sub_82114910 es uno solo (iw_minijuegos.cpp, tope de distancia de B3): lo llama al entrar.
namespace dbz3::escenarios {
void ComprobarZonaB(PPCContext& ctx, uint8_t* base);
}
namespace dbz3::escenarios {
// NIEVE PROPIA (X1esc 23/10): B3 no tiene el efecto 0x96 de B2 (stub sub_820A3A08) ni un builtin de clima. En Montanas
// nevadas (entrada 5007) el port dibuja copos 2D sobre la imagen del juego. Densidad, tamano y velocidad: medidos a ojo en
// la captura de PCSX2 (b2_699391_05) [H: sin leer los #ACE de B2]. Solo mientras el combate llama a TickNubes.
static std::atomic<int64_t> g_nieve_ms{0};
static int64_t AhoraMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
namespace S = dbz3::ingame::style;
class NievePanel : public rex::ui::ImGuiDialog {
 public:
  explicit NievePanel(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}

 protected:
  struct Copo { float x, y, vy, fase, r, a; };
  std::vector<Copo> copos_;
  uint32_t rng_ = 12345;
  float Al() { rng_ = rng_ * 1664525u + 1013904223u; return float(rng_ >> 8) / 16777216.f; }
  void OnDraw(ImGuiIO& io) override {
    if (AhoraMs() - g_nieve_ms.load() > 250) { copos_.clear(); return; }
    const S::Imagen g = S::GuestImage(io);
    const ImVec2 sz = g.Size();
    if (sz.x < 50 || sz.y < 50) return;
    if (copos_.empty()) {
      for (int i = 0; i < 220; ++i) copos_.push_back({Al(), Al(), 0.10f + 0.20f * Al(), Al() * 6.28f, 1.0f + 2.2f * Al(), 0.55f + 0.4f * Al()});
    }
    const float dt = std::min(0.1f, io.DeltaTime);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    for (Copo& c : copos_) {
      c.y += c.vy * dt;                                  // alturas de imagen por segundo
      c.fase += dt * 1.3f;
      c.x += std::sin(c.fase) * 0.012f * dt * 6.f + 0.012f * dt;   // vaiven y viento suave hacia la derecha
      if (c.y > 1.f) { c.y -= 1.f; c.x = Al(); }
      if (c.x > 1.f) c.x -= 1.f;
      if (c.x < 0.f) c.x += 1.f;
      const ImVec2 p(g.p0.x + c.x * sz.x, g.p0.y + c.y * sz.y);
      dl->AddCircleFilled(p, c.r * sz.y / 540.f + 0.6f, IM_COL32(255, 255, 255, int(c.a * 255)), 8);
    }
  }
};
static void CrearNievePanel() {
  static NievePanel* panel = nullptr;
  auto* rt = rex::Runtime::instance();
  if (!panel && rt && rt->imgui_drawer()) panel = new NievePanel(rt->imgui_drawer());
}
static void TickNieve() {
  if (!REXCVAR_GET(dbz3_nieve_propia) || g_activa < 0 || g_altas[size_t(g_activa - kSerie)].entrada != 5007) return;
  static bool pedido = false;
  if (!pedido) { pedido = true; dbz3::launcher::DeferUi(&CrearNievePanel); }
  g_nieve_ms = AhoraMs();
}

// =====================================================================================================================
// DS63 - CLIMA, DESTELLOS, PARTICULAS Y SUELO EN MOSAICO DE INFINITE WORLD
//
// Traduccion de las piezas visibles que quedaron en DS59 (38 faltas de profundidad 0-1). Datos:
//  - ClimateScript (EU 0x1E2150): el efecto de nieve/lluvia de ELF 0x44B4F0/0x44B540 ("SNOW") y 0x44B520/0x44B570
//    (caja 30x30, base -200, color 0.7/0.6/0.5, tamano 1.0, velocidad 0.3..3.5, 102 particulas).
//  - Rain/SnowToTheGroundEffect (EU 0x1E1FC0): MapLoader del efecto "Sand Dust" (0x493E08) = salpicaduras al suelo.
//  - s_Sand_Dust (EU 0x1E22E0 y su duplicado 0x1E3680): MapLoader del efecto "Sand Dust" (0x493E20/0x493E50).
//  - s_LensFlare (EU 0x1DE690) / Stage_SetupObjectsLensFlareB (EU 0x1E24E0): efecto "LensFlare" (0x493D58) y la
//    tabla de escalas de ELF 0x44A5E0 (16 B: tamano, distancia, intensidad, alfa).
//  - Stage_DrawTiledGround (EU 0x1E2590): 47 copias en rejilla de 450 alrededor de la camara (tabla 0x44B5B0).
// Los campos de IW que convierte campos_iw.py NO traen clima en el original: su paquete (#AMB de 881..909) no tiene
// #AME de RAIN/Sand Dust y su minijuego monta la escena con MiniGame_LoadStageModel, no con
// Stage_SetupObjectsWithClimate. Por eso el conversor no escribe `clima`/`polvo`/`destello` en sus stage.toml; el
// sistema queda listo para las altas que si los declaren (escenarios de combate de IW y mods) y no inventa clima.
// Dibujo: particulas y destellos con la camara del combate (ps2::CamaraCombate); suelo en mosaico con ps2::Escena y
// el modelo original del AFS de IW del jugador.
// =====================================================================================================================
struct CopaIw {
  float x = 0, y = 0, z = 0;
  float fase = 0, tam = 1;
  int grupo = 0;   // indice en Alta::climas (un alta puede declarar clima y polvo a la vez)
};
struct Salpicadura {
  float x = 0, y = 0, z = 0, edad = 0, vida = 0.25f;
};
struct ClimaIwEstado {
  std::vector<CopaIw> copos;
  std::vector<Salpicadura> salpicaduras;
  uint32_t zdd = 0;
  uint32_t sem = 0x13579BDFu;
  float t = 0;
};
static ClimaIwEstado g_clima_estado;
static std::mutex g_clima_mutex;   // las gotas se mueven en el hilo del juego y se pintan en el de la interfaz
// 12/11 POST/F1-CLIMA: alta virtual para los escenarios sin clima propio con la lluvia/nieve de Clima vivo
// (dbz3::clima::Precipitacion). Solo lleva `climas`; el resto del sistema de IW la trata como un alta mas.
static Alta g_alta_nativa;
static std::atomic<int64_t> g_clima_ms{0};
static std::atomic<int64_t> g_destello_ms{0};
static std::atomic<int64_t> g_mosaico_ms{0};
static std::mutex g_mosaico_mutex;
static ps2::Modelo g_mosaico_modelo;
static bool g_mosaico_modelo_listo = false;
static uint32_t g_mosaico_zdd = 0;

static float RndClima(uint32_t& s) {
  s = s * 1664525u + 1013904223u;
  return float(s >> 8) / 16777216.0f;
}

// EU 0x1E2150 ClimateScript: monta el clima del escenario para la variante activa. El original crea el efecto
// "RAIN" (0x493E18) en la variante 1 y, en la 0, el polvo de arena (s_Sand_Dust). Aqui cada alta declara sus
// emisores en stage.toml (`clima`/`polvo`); `setup` conserva el nombre de la funcion original.
// EU 0x1E1E90 Stage_SetupObjectsWithClimate
// EU 0x1E23C0 Stage_SetupObjectsWithSandDust
// EU 0x1E2150 ClimateScript
static void MontarClima(const Alta& a) {
  if (!REXCVAR_GET(dbz3_clima_iw)) return;
  g_clima_estado.copos.clear();
  g_clima_estado.salpicaduras.clear();
  g_clima_estado.t = 0;
  for (size_t gi = 0; gi < a.climas.size(); ++gi) {
    const ClimaP& c = a.climas[gi];
    if ((c.tipo == "dust" && !a.usa_polvo) || (c.tipo != "dust" && !a.usa_clima)) continue;
    // El emisor de nieve/lluvia de IW (ClimateScript 0x1E2150 -> Rain_SnowFallingEffect 0x44B4F0) crea 102
    // particulas; si el stage.toml no trae `n` se usa ese numero, no un 220 inventado.
    const uint32_t n = std::min<uint32_t>(c.n ? c.n : 102u, 4000u);
    for (uint32_t i = 0; i < n; ++i) {
      CopaIw p;
      p.grupo = int(gi);
      p.x = RndClima(g_clima_estado.sem) * 2 - 1;
      p.y = RndClima(g_clima_estado.sem);
      p.z = RndClima(g_clima_estado.sem) * 2 - 1;
      p.fase = RndClima(g_clima_estado.sem) * 6.2831853f;
      p.tam = 0.5f + RndClima(g_clima_estado.sem);
      g_clima_estado.copos.push_back(p);
    }
  }
}

// EU 0x1E1FC0 Rain/SnowToTheGroundEffect: al llegar una particula al suelo (Altura de suelo_iw) nace la
// salpicadura del efecto "Sand Dust" (0x493E08). La vida la fija el emisor del original (8 cuadros para la linea
// de impacto, tabla 0x44B520: 30/30/-200 y 8/-4/8/-4).
// EU 0x1E1FC0 Rain/SnowToTheGroundEffect
// EU 0x1E22E0 s_Sand_Dust
// EU 0x1E3680 s_Sand_Dust (duplicado de profundidad 1)
static void TickClima(const Alta& a, float dt) {
  // DS78: el destello (s_LensFlare 0x1DE690) es independiente del clima. Antes su reloj solo se refrescaba al final de
  // esta funcion, que sale antes si el alta no declara `clima`/`polvo`: un setup LensFlare sin clima no lo dibujaba.
  if (a.usa_destello && !a.destellos.empty()) g_destello_ms = AhoraMs();
  if (!REXCVAR_GET(dbz3_clima_iw) || a.climas.empty() || (!a.usa_clima && !a.usa_polvo)) return;
  std::lock_guard<std::mutex> lg(g_clima_mutex);
  g_clima_ms = AhoraMs();
  g_clima_estado.t += dt;
  uint8_t* base = BaseGuest();
  const uint32_t zdd = REX_LOAD_U32(kG + 32);
  if (zdd != g_clima_estado.zdd) {
    g_clima_estado.zdd = zdd;
    MontarClima(a);
  }
  const uint32_t mgr = REX_LOAD_U32(kMgrPtr);
  float cx = 0, cz = 0;
  bool hay = false;
  if (base && mgr) {
    float ojo[3], mira[3];
    if (dbz3::cine::LeerCamara(base, ojo, mira) && (ojo[0] != 0 || ojo[2] != 0)) cx = ojo[0], cz = ojo[2], hay = true;
    else cx = LeeFl(mgr + 2096 + 64), cz = LeeFl(mgr + 2096 + 72), hay = true;
  }
  if (!hay) return;
  // Clima vivo: la caja va con la camara, pero las gotas son del mundo (si no, al girar llovia pegado a la pantalla)
  const bool nativa = &a == &g_alta_nativa;
  static float ant_x = 0, ant_y = 0, ant_z = 0;
  float mov[3] = {};
  if (nativa) {
    float ojo[3] = {}, mira[3];
    dbz3::cine::LeerCamara(base, ojo, mira);
    mov[0] = cx - ant_x, mov[1] = ojo[1] - ant_y, mov[2] = cz - ant_z;
    ant_x = cx, ant_y = ojo[1], ant_z = cz;
  }
  for (size_t gi = 0; gi < a.climas.size(); ++gi) {
    const ClimaP& c = a.climas[gi];
    if ((c.tipo == "dust" && !a.usa_polvo) || (c.tipo != "dust" && !a.usa_clima)) continue;
    const float hx = c.area * 0.5f, hz = c.area * 0.5f;
    const float caida = c.vel > 0 ? c.vel : 60.0f;
    const float viento = c.viento;
    for (CopaIw& p : g_clima_estado.copos) {
      if (p.grupo != int(gi)) continue;
      p.fase += dt * (c.tipo == "dust" ? 2.4f : 1.1f);
      const float vaiv = (c.tipo == "rain" ? 0.0f : 0.35f) * std::sin(p.fase);
      p.x += (vaiv * caida * 0.15f + viento) * dt;
      p.z += std::cos(p.fase * 0.7f) * (c.tipo == "dust" ? 12.0f : 1.5f) * dt;
      p.y -= caida * dt;
      if (nativa) {
        p.x -= mov[0] / hx, p.y -= mov[1] / c.alto, p.z -= mov[2] / hz;
        p.x -= 2 * std::floor((p.x + 1) * 0.5f), p.y -= std::floor(p.y), p.z -= 2 * std::floor((p.z + 1) * 0.5f);
        continue;
      }
      // posicion en mundo: centro de la camara + caja normalizada
      const float wx = cx + p.x * hx, wz = cz + p.z * hz;
      const float wy = p.y * c.alto;
      const float suelo = dbz3::suelo_iw::Altura(wx, wz, 0.0f);
      if (wy <= suelo || p.y <= 0.0f) {
        // EU 0x1E1FC0: salpicadura en el punto de impacto (solo lluvia/nieve, no polvo)
        // (Clima vivo no llega aqui: su suelo no es el de suelo_iw y los anillos quedaban flotando)
        if (c.tipo != "dust" && g_clima_estado.salpicaduras.size() < 400)
          g_clima_estado.salpicaduras.push_back({wx, suelo + 0.5f, wz, 0.0f, 0.25f});
        p.y += 1.0f;
        p.x = RndClima(g_clima_estado.sem) * 2 - 1;
        p.z = RndClima(g_clima_estado.sem) * 2 - 1;
      }
      if (p.x < -1) p.x += 2; else if (p.x > 1) p.x -= 2;
      if (p.z < -1) p.z += 2; else if (p.z > 1) p.z -= 2;
    }
  }
  for (Salpicadura& s : g_clima_estado.salpicaduras) s.edad += dt;
  std::erase_if(g_clima_estado.salpicaduras, [](const Salpicadura& s) { return s.edad >= s.vida; });
}

// Tabla de ELF 0x44B5B0 (EU): 47 vectores xyz de la rejilla del suelo (paso 450; el original copia 0x5E palabras =
// 47 x 4 floats). Stage_DrawTiledGround (EU 0x1E2590) dibuja el modelo del suelo en cada uno de ellos.
static const float kMosaicoOff[47][3] = {
    {1350, 0, -900}, {1350, 0, -450}, {1350, 0, 0},    {1350, 0, 450},   {1350, 0, 900},
    {900, 0, -1350}, {900, 0, -900},  {900, 0, -450},  {900, 0, 0},     {900, 0, 450},
    {900, 0, 900},   {900, 0, 1350},  {450, 0, -1350}, {450, 0, -900},  {450, 0, -450},
    {450, 0, 0},     {450, 0, 450},   {450, 0, 900},   {450, 0, 1350},  {0, 0, -1800},
    {0, 0, -1350},   {0, 0, -900},    {0, 0, -450},    {0, 0, 0},       {0, 0, 450},
    {0, 0, 900},     {0, 0, 1350},    {0, 0, 1800},    {-450, 0, -1350}, {-450, 0, -900},
    {-450, 0, -450}, {-450, 0, 0},    {-450, 0, 450},  {-450, 0, 900},  {-450, 0, 1350},
    {-900, 0, -1350}, {-900, 0, -900}, {-900, 0, -450}, {-900, 0, 0},   {-900, 0, 450},
    {-900, 0, 900},  {-900, 0, 1350}, {-1350, 0, -900}, {-1350, 0, -450}, {-1350, 0, 0},
    {-1350, 0, 450}, {-1350, 0, 900},
};

// EU 0x1E2590 Stage_DrawTiledGround: carga una vez el modelo original del suelo (si el alta lo declara en
// stage.toml) y lo deja listo para las 47 copias. `mosaico = "paso,afs,amb_hijo,amo,amt,variante"`.
// EU 0x1E2590 Stage_DrawTiledGround
static void CargarMosaico(const MosaicoP& m) {
  if (!m.on || !REXCVAR_GET(dbz3_mosaico_iw)) return;
  uint8_t* base = BaseGuest();
  if (!base) return;
  const uint32_t zdd = REX_LOAD_U32(kG + 32);
  if (zdd == g_mosaico_zdd) return;
  g_mosaico_zdd = zdd;
  {
    std::lock_guard<std::mutex> lg(g_mosaico_mutex);
    g_mosaico_modelo_listo = false;
    g_mosaico_modelo = ps2::Modelo{};
  }
  pasarela::AfsPs2 afs;
  if (!afs.Abrir(pasarela::BuscarIW(), "DATA_CMN.AFS")) return;
  const std::vector<uint8_t> e = afs.Entrada(m.afs);
  if (e.empty()) return;
  ps2::Modelo mod;
  if (m.amb_hijo == 0xFFFFFFFFu) {
    mod = ps2::CargarDeAfs(afs, m.amo, m.amt, false);
  } else {
    const std::vector<uint8_t> amb = pasarela::HijoAmb(e, m.amb_hijo);
    if (amb.empty()) return;
    mod = ps2::CargarModelo(amb, m.amo, m.amt, m.variante);
  }
  if (!mod.malla) return;
  size_t tris = mod.malla.tris.size();
  {
    std::lock_guard<std::mutex> lg(g_mosaico_mutex);
    g_mosaico_modelo = std::move(mod);
    g_mosaico_modelo_listo = true;
  }
  g_mosaico_ms = AhoraMs();
  REXLOG_INFO("dbz3 escenarios: mosaico: modelo del suelo cargado ({} triangulos; tabla 0x44B5B0, 47 copias)", tris);
}

// DS63: atlas opcional del AFS de IW del jugador. `afs` = entrada de DATA_CMN (paquete de escenario o #AMT),
// `hijo` = hijo #AMT dentro de su #AMB (0xFFFFFFFF = la entrada entera), `tex` = indice de TexturaAmt.
static bool CargarTexturaIw(uint32_t afs_e, uint32_t hijo, uint32_t tex, pasarela::Imagen& out) {
  pasarela::AfsPs2 afs;
  if (!afs.Abrir(pasarela::BuscarIW(), "DATA_CMN.AFS")) return false;
  std::vector<uint8_t> e = afs.Entrada(afs_e);
  if (e.empty()) return false;
  std::vector<uint8_t> amt;
  if (hijo != 0xFFFFFFFFu) {
    amt = pasarela::HijoAmb(e, hijo);
    if (amt.empty()) {   // paquete de escenario: el banco de efectos va en su #AMB (hijo 4)
      const std::vector<uint8_t> amb = pasarela::HijoAmb(e, 4);
      if (!amb.empty()) amt = pasarela::HijoAmb(amb, hijo);
    }
  } else {
    amt = std::move(e);
  }
  if (amt.empty()) return false;
  out = pasarela::TexturaAmt(amt, int(tex));
  return bool(out);
}

class ClimaIwPanel : public rex::ui::ImGuiDialog {
 public:
  explicit ClimaIwPanel(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}

 protected:
  const ps2::Tex* TexDe(uint32_t afs, uint32_t hijo, uint32_t tex, bool prof = false) {
    if (!afs) return nullptr;
    const uint64_t k = (uint64_t(afs) << 40) ^ (uint64_t(hijo & 0xFFFFFFu) << 16) ^ uint64_t(tex & 0xFFFFu) ^
                       (uint64_t(prof) << 63);
    auto it = tex_cache_.find(k);
    if (it != tex_cache_.end()) return it->second ? &it->second : nullptr;
    pasarela::Imagen im;
    if (!CargarTexturaIw(afs, hijo, tex, im)) {
      tex_cache_.emplace(k, ps2::Tex{});
      return nullptr;
    }
    auto [p, ok] = tex_cache_.emplace(k, ps2::Crear(im, prof));
    return ok && p->second ? &p->second : nullptr;
  }

  void OnDraw(ImGuiIO& io) override {
    DibujarClima(io);
    g_b2_motor.solar.Pintar(io);
    g_b2_motor.fundido.Pintar(io);
    // B2-24/B2-26: PMODE ALP 0xE5 sobre negro. El manejador de VSync PAL (b2.c:46335) lo
    // reescribe en CADA cuadro: tambien en la transicion de Base, no solo en Shenron/tarjeta.
    const bool transicion = g_b2_motor.activo && g_b2.grupo == 0 && REXCVAR_GET(dbz3_b2_transicion_base) &&
                            REXCVAR_GET(dbz3_b2_combate_alp);   // B5 22/12: solo con todo el combate atenuado; suelta daba un salto de brillo
    if (transicion || CombateB2ConAlp(io))
      ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize,
                                                    IM_COL32(0, 0, 0, 255 - 0xE5));
  }
  // Solo con un escenario de B2 (entradas 5000-5008) y la camara de combate viva: menus y escenarios de B3 no cambian.
  bool CombateB2ConAlp(ImGuiIO& io) {
    if (!REXCVAR_GET(dbz3_b2_combate_alp) || g_activa < kSerie) return false;
    const int entrada = g_altas[size_t(g_activa - kSerie)].entrada;
    uint8_t* base = entrada >= 5000 && entrada <= 5008 ? BaseGuest() : nullptr;
    return base && ps2::CamaraCombate(base, io.DisplaySize).ok;
  }
  void DibujarClima(ImGuiIO& io) {
    const bool clima = AhoraMs() - g_clima_ms.load() < 250;
    const bool destello = AhoraMs() - g_destello_ms.load() < 250;
    const bool mosaico = AhoraMs() - g_mosaico_ms.load() < 250;
    if (!clima && !destello && !mosaico) return;
    uint8_t* base = BaseGuest();
    if (!base) return;
    const ps2::Camara cam = ps2::CamaraCombate(base, io.DisplaySize);
    if (!cam.ok) return;
    const Alta& a = g_activa < 0 ? g_alta_nativa : g_altas[size_t(g_activa - kSerie)];
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    // EU 0x1E2590 Stage_DrawTiledGround: 47 copias alrededor de la camara cuantizada a 450 (el original:
    // floor(cam/450)*450; cada copia suma su vector de 0x44B5B0).
    if (mosaico && REXCVAR_GET(dbz3_mosaico_iw) && a.mosaico.on) {
      std::lock_guard<std::mutex> lg(g_mosaico_mutex);
      if (g_mosaico_modelo_listo && g_mosaico_modelo.malla) {
        if (!tex_intentado_) {
          tex_intentado_ = true;
          tex_mosaico_ = ps2::Texturas(g_mosaico_modelo);
        }
        float ojo[3], mira[3];
        float ox = 0, oz = 0;
        if (dbz3::cine::LeerCamara(base, ojo, mira)) ox = ojo[0], oz = ojo[2];
        const float qx = std::floor(ox / a.mosaico.paso) * a.mosaico.paso;
        const float qz = std::floor(oz / a.mosaico.paso) * a.mosaico.paso;
        ps2::Escena esc;
        esc.Empezar();
        for (const auto& off : kMosaicoOff)
          esc.Poner(cam, g_mosaico_modelo.malla, tex_mosaico_, {qx + off[0], 0, qz + off[2]}, 0.0f, 1.0f);
        esc.Pintar(bg);
      }
    }
    // EU 0x1E2150 ClimateScript / EU 0x1E1FC0 / EU 0x1E22E0: particulas y salpicaduras.
    const bool nativa = g_activa < 0 || a.climas.empty();   // la lluvia de Clima vivo
    const std::vector<ClimaP>& climas = nativa ? g_alta_nativa.climas : a.climas;
    std::lock_guard<std::mutex> lg_clima(g_clima_mutex);
    if (clima && REXCVAR_GET(dbz3_clima_iw) && !climas.empty()) {
      const uint32_t mgr = REX_LOAD_U32(kMgrPtr);
      float cx = 0, cz = 0, suelo_caja = 0;
      bool hay = false;
      if (mgr) {
        float ojo[3], mira[3];
        if (dbz3::cine::LeerCamara(base, ojo, mira) && (ojo[0] != 0 || ojo[2] != 0)) cx = ojo[0], cz = ojo[2], suelo_caja = ojo[1], hay = true;
        else cx = LeeFl(mgr + 2096 + 64), cz = LeeFl(mgr + 2096 + 72), hay = true;
      }
      // 12/11 POST/F1-CLIMA-2: con el z-buffer del juego (via R15 de ps2::Escena, como iw_ame.h) las gotas y copos
      // quedan detras de los luchadores y del terreno; y se apagan en las franjas del HUD (arriba barras, abajo ki),
      // que el juego pinta antes que esta capa.
      const bool con_z = cam.za > 0 && ps2::EstadoProfundidad() >= 1;
      if (con_z) { static bool pedido = false; if (!pedido) pedido = rex::cvar::SetFlagByName("dbz3_ui_depth", "true"); }
      if (con_z && !blanca_z_) {
        pasarela::Imagen im;
        im.w = im.h = 1;
        im.rgba = {255, 255, 255, 255};
        blanca_z_ = ps2::Crear(im, true);
        im.w = im.h = 32;   // copo: disco con el borde difuminado
        im.rgba.assign(32 * 32 * 4, 255);
        for (int i = 0; i < 32 * 32; ++i) {
          const float x = (float(i % 32) - 15.5f) / 15.5f, y = (float(i / 32) - 15.5f) / 15.5f;
          const float f = std::clamp((1.0f - std::sqrt(x * x + y * y)) / 0.65f, 0.0f, 1.0f);
          im.rgba[size_t(i) * 4 + 3] = uint8_t(255.0f * f * f * (3.0f - 2.0f * f));
        }
        copo_z_ = ps2::Crear(im, true);
      }
      const float alto_px = io.DisplaySize.y;
      auto hud = [&](float y) {   // 0 en la franja del HUD de B3 (barras y reloj, arriba), 1 por debajo
        auto liso = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        return liso((y / alto_px - 0.18f) / 0.08f);
      };
      // y un recorte duro de esa franja: la gota es una linea larga y su punta se metia en las barras (captura v3)
      const bool recorte = nativa;
      const float entra = std::min(1.0f, g_clima_estado.t / 1.5f);   // empieza a llover poco a poco
      auto quad = [&](const ps2::Tex& t, const ImVec2 q[4], float z, ImU32 col) {
        const ImVec2 u[4] = {ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1)};
        fg->PushTextureID(t.id());
        fg->PrimReserve(6, 4);
        const unsigned b = fg->_VtxCurrentIdx;
        for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) fg->PrimWriteIdx(ImDrawIdx(b + i));
        for (int i = 0; i < 4; ++i) fg->PrimWriteVtx(q[i], ps2::Empaquetar(u[i], z), col);
        fg->PopTextureID();
      };
      if (hay) {
        if (recorte) fg->PushClipRect(ImVec2(0, 0.18f * alto_px), io.DisplaySize, true);
        for (size_t gi = 0; gi < climas.size(); ++gi) {
          const ClimaP& c = climas[gi];
          const uint32_t col = c.color;
          const int cr = int((col >> 16) & 0xFF), cg = int((col >> 8) & 0xFF), cb = int(col & 0xFF);
          const float hx = c.area * 0.5f, hz = c.area * 0.5f;
          for (const CopaIw& p : g_clima_estado.copos) {
            if (p.grupo != int(gi)) continue;
            const float wx = cx + p.x * hx, wz = cz + p.z * hz;
            const float wy = nativa ? suelo_caja + (p.y - 0.45f) * c.alto : p.y * c.alto;   // con la camara arriba tambien llueve
            ImVec2 s;
            float k = 0;
            if (!cam.P({wx, wy, wz}, s, k)) continue;
            const float tam = std::clamp(p.tam * c.tam * k, 0.6f, 24.0f);
            const float vis = nativa ? hud(s.y) * entra : 1.0f;   // solo el clima vivo de B3 (las altas de IW, tal cual)
            if (vis <= 0.01f) continue;
            if (con_z && nativa) {
              const float z = cam.Prof(k);
              const ps2::Tex* tz = TexDe(c.afs, c.hijo_amt, c.tex, true);
              if (c.tipo == "rain" && !(tz && *tz)) {
                ImVec2 s2;
                float k2 = 0;
                const float l3 = c.tam * 6.0f;   // el trazo sigue la caida, inclinada por el viento
                if (!cam.P({wx - l3 * c.viento * hx / (c.vel * c.alto), wy + l3, wz}, s2, k2)) continue;
                const float an = std::max(1.0f, tam * 0.25f) * 0.5f;
                float dx = s2.x - s.x, dy = s2.y - s.y;
                const float l = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
                dx = -dy / l * an, dy = (s2.x - s.x) / l * an;
                const ImVec2 q[4] = {ImVec2(s.x + dx, s.y + dy), ImVec2(s2.x + dx, s2.y + dy), ImVec2(s2.x - dx, s2.y - dy),
                                     ImVec2(s.x - dx, s.y - dy)};
                quad(blanca_z_, q, z, IM_COL32(cr, cg, cb, int(150 * vis)));
              } else {
                const ImVec2 q[4] = {ImVec2(s.x - tam, s.y - tam), ImVec2(s.x + tam, s.y - tam), ImVec2(s.x + tam, s.y + tam),
                                     ImVec2(s.x - tam, s.y + tam)};
                // sin textura de IW: copo redondo y suave
                if (tz && *tz) quad(*tz, q, z, IM_COL32(cr, cg, cb, int(210 * vis)));
                else {
                  // POST2: un halo oscuro detras del copo para que se lea tambien sobre cielos claros (Namek)
                  auto copo = [&](float r, ImU32 color) {
                    const ImVec2 o[4] = {ImVec2(s.x - r, s.y - r), ImVec2(s.x + r, s.y - r), ImVec2(s.x + r, s.y + r), ImVec2(s.x - r, s.y + r)};
                    quad(copo_z_, o, z, color);
                  };
                  if (c.tipo != "snow" || !REXCVAR_GET(dbz3_iw_nieve_sin_halo)) copo(tam * 1.7f, IM_COL32(20, 30, 60, int(80 * vis)));
                  copo(tam * 1.05f, IM_COL32(cr, cg, cb, int(240 * vis)));
                }
              }
              continue;
            }
            const ps2::Tex* at = TexDe(c.afs, c.hijo_amt, c.tex);
            if (at && *at) {
              const int alfa = c.tipo == "dust" ? 90 : 210;
              fg->AddImage(at->id(), ImVec2(s.x - tam, s.y - tam), ImVec2(s.x + tam, s.y + tam), ImVec2(0, 0),
                           ImVec2(1, 1), IM_COL32(cr, cg, cb, alfa));
              continue;
            }
            if (c.tipo == "rain") {
              ImVec2 s2;
              float k2 = 0;
              if (!cam.P({wx, wy + c.tam * 6.0f, wz}, s2, k2)) continue;
              fg->AddLine(s, s2, IM_COL32(cr, cg, cb, int(170 * vis)), std::max(1.0f, tam * 0.25f));
            } else {
              const int alfa = c.tipo == "dust" ? 70 : 190;
              fg->AddCircleFilled(s, tam, IM_COL32(cr, cg, cb, int(alfa * vis)));
            }
          }
        }
        if (recorte) fg->PopClipRect();
        // EU 0x1E1FC0 Rain/SnowToTheGroundEffect: salpicadura (anillo que crece y se apaga).
        for (const Salpicadura& sp : g_clima_estado.salpicaduras) {
          ImVec2 s;
          float k = 0;
          if (!cam.P({sp.x, sp.y, sp.z}, s, k)) continue;
          const float t = std::clamp(sp.edad / sp.vida, 0.0f, 1.0f);
          fg->AddCircle(s, (2.0f + 10.0f * t) * k, IM_COL32(230, 240, 255, int(150 * (1 - t))), 12,
                        std::max(1.0f, 2.0f * k));
        }
      }
    }
    // EU 0x1DE690 s_LensFlare
    // EU 0x1E24E0 Stage_SetupObjectsLensFlareB
    // Destello de pantalla en la direccion
    // del sol. La tabla 0x44A5E0 da el tamano y la intensidad; aqui el color y el tamano vienen del stage.toml.
    if (destello && a.usa_destello && REXCVAR_GET(dbz3_destello_iw)) {
      for (const DestelloP& d : a.destellos) {
        ImVec2 s;
        float k = 0;
        if (!cam.P({d.x, d.y, d.z}, s, k)) continue;
        if (s.x < -io.DisplaySize.x || s.y < -io.DisplaySize.y || s.x > 2 * io.DisplaySize.x ||
            s.y > 2 * io.DisplaySize.y)
          continue;
        const int cr = int((d.color >> 16) & 0xFF), cg = int((d.color >> 8) & 0xFF), cb = int(d.color & 0xFF);
        const float tam = std::clamp(d.tam * k, 4.0f, 400.0f);
        const ps2::Tex* at = TexDe(d.afs, d.hijo_amt, d.tex);
        if (at && *at) {
          fg->AddImage(at->id(), ImVec2(s.x - tam, s.y - tam), ImVec2(s.x + tam, s.y + tam), ImVec2(0, 0), ImVec2(1, 1),
                       IM_COL32(255, 255, 255, 200));
          continue;
        }
        fg->AddCircleFilled(s, tam, IM_COL32(cr, cg, cb, 40), 48);
        fg->AddCircleFilled(s, tam * 0.55f, IM_COL32(cr, cg, cb, 70), 48);
        fg->AddCircleFilled(s, tam * 0.22f, IM_COL32(255, 255, 255, 140), 32);
        for (int j = 1; j <= 3; ++j)   // fantasmas del flare a lo largo de la linea al centro
          fg->AddCircleFilled(ImVec2(s.x + (io.DisplaySize.x * 0.5f - s.x) * (0.18f * j),
                                     s.y + (io.DisplaySize.y * 0.5f - s.y) * (0.18f * j)),
                              tam * (0.18f - 0.03f * j), IM_COL32(cr, cg, cb, 26), 24);
      }
    }
  }

 private:
  std::vector<ps2::Tex> tex_mosaico_;
  bool tex_intentado_ = false;
  std::map<uint64_t, ps2::Tex> tex_cache_;
  ps2::Tex blanca_z_, copo_z_;   // con prueba de Z: 1x1 blanca (gotas) y disco suave (copos sin textura)
};
static void CrearClimaPanel() {
  static ClimaIwPanel* panel = nullptr;
  auto* rt = rex::Runtime::instance();
  if (!panel && rt && rt->imgui_drawer()) panel = new ClimaIwPanel(rt->imgui_drawer());
}
// Se llama cada cuadro desde PasoCapas. Deja el panel pedido una sola vez.
static void TickClimaIw(const Alta& a) {
  if (a.climas.empty() && a.destellos.empty() && !a.mosaico.on) return;
  static bool pedido = false;
  if (!pedido) { pedido = true; dbz3::launcher::DeferUi(&CrearClimaPanel); }
  if (a.mosaico.on) g_mosaico_ms = AhoraMs();
  CargarMosaico(a.mosaico);
}

// EU 0x306570 Node_ScrollBackgroundUV: las 8 capas UV del fondo del campo (iRam0049cdb8+0x5f0). El original suma a cada
// capa, CUADRO A CUADRO, su base (capa[0], capa[1]) y, en los minijuegos de vuelo, el arrastre por el movimiento de la
// camara (capa[2]*dx, capa[3]*dz) recortado a la extension del mundo cuando el flag del #MCF lo pide (bits 1 y 2), y la
// envuelve en [0,1). Aqui la capa mueve las ventanas de las partes de cielo/nubes del #ZDD cargado (misma firma de 3
// ventanas, 132 B). Lo llama ComprobarZonaB desde sub_82114910, a su vez desde sub_8210E700.
// EU 0x1E0EE0 Stage_UpdateTick: por cuadro, si no hay pausa, copia el delta de tiempo (fRam004db2c4 = *(ca70+0x8B80))
// y llama a Task_RunUpdateCallbacks (l.183569-183590). Aqui el delta es el reloj real del cuadro (dt, topado a 0,25 s)
// y la lista de updates es la del alta: este es el unico punto por cuadro de las animaciones del escenario.
// DIFIERE LUNA_ESCEN2_0 (DS64), no aplicado: las guardas +0x8b7c/+0x8d26/+0x8bb0/+0x8bd8 y el delta +0x8b80 son
// offsets del gestor de IW (iRam0049ca70), NO del mgr de B3 (0x823D6CF4); leerlos en el mgr de B3 seria inventar.
// solIWX 3/11: tambien se ejecuta en la presentacion (medido: UV avanza en estado1);
// la guarda 3/4/5/8 de iw_minijuegos.cpp es POSTERIOR a ComprobarZonaB, no limita PasoCapas.
// El delta real equivale a fRam004db2c4=1 a 60 Hz. Queda [H] localizar pausa/delta del mgr B3.
// EU 0x1DDB50 Task_RunUpdateCallbacks: recorre la lista de nodos de MapLoader y llama a la funcion de update de cada
// uno (UV del suelo y del cielo 0x1E2750/0x1E29A0, UV de objeto 0x1E2C60, material 0x1DD590, modelo 0x1DD660 y UV de
// modelo 0x1DD4F0). Aqui se recorren las nubes/capas, los materiales y los dinamicos del alta.
// DIFIERE LUNA_ESCEN2_0 (DS64), estructura que no cambia lo que se ve: 0x1DDB50 omite los callbacks con bits 0x2800
// de la lista PS2; el port no tiene esos nodos (sus listas son las del stage.toml) y recorre entera la suya. 0x1E2880
// dibuja el cielo con pases GS y niebla alrededor, que en B3 son del renderizador (src/clima.cpp sub_820C2058). Y
// 0x1E2750/0x1E29A0 recorren los registros de canal de 16 B del objeto con mascara 0x3C00 y llaman Anim_StepUvAnim;
// el port aplica la capa del #MCF a las ventanas (una vez por parte) y el #MTA lo llevan los minijuegos
// (src/iw_minijuegos.cpp AplicarDerivaUv, src/iw_mini_vuelo.cpp AplicarDerivaUvCasa). No se replica la lista PS2.
// 12/11 POST/F1-CLIMA: lluvia o nieve de Clima vivo en los escenarios de B3, con el mismo emisor de IW (TickClima).
// Medidas en unidades de IW como las altas; la caida y el viento del emisor van en cajas por segundo.
static void TickClimaNativo() {
  const int tipo = dbz3::clima::Precipitacion();
  static int puesto = 0;
  if (!tipo) { puesto = 0; return; }
  Alta& a = g_alta_nativa;
  if (tipo != puesto) {
    puesto = tipo;
    ClimaP c;
    c.tipo = tipo == 2 ? "snow" : "rain";
    if (tipo == 2) c.n = 700, c.tam = 2.8f, c.vel = 0.12f, c.area = 1400, c.alto = 500, c.color = 0xF4F8FF, c.viento = 0.03f;
    else if (tipo == 4) c.n = 1150, c.tam = 9.0f, c.vel = 2.3f, c.area = 1600, c.alto = 700, c.color = 0xB8CCE8, c.viento = 0.45f;
    else c.n = 700, c.tam = 8.0f, c.vel = 1.6f, c.area = 1600, c.alto = 700, c.color = 0xB4C4DC, c.viento = 0.06f;
    std::lock_guard<std::mutex> lg(g_clima_mutex);
    a.climas.assign(1, c);
    a.usa_clima = true;
    g_clima_estado.zdd = 0;   // TickClima vuelve a montar el emisor
  }
  static bool pedido = false;
  if (!pedido) { pedido = true; dbz3::launcher::DeferUi(&CrearClimaPanel); }
  static auto t_ant = std::chrono::steady_clock::now();
  const auto ahora = std::chrono::steady_clock::now();
  const float dt = std::min(0.25f, std::chrono::duration<float>(ahora - t_ant).count());
  t_ant = ahora;
  if (dt > 0.f) TickClima(a, dt);
}

// Los vertices que lee la GPU estan en el bufer que sube 82080DA8, no en el #ZDD. Grupo del #ZDD: +32 materiales, +40
// objeto (bufer en +28; metodo +4 abre y +8 cierra), +44 bytes de vertices, +48 fin de los vertices (indices).
// Devuelve 0 si el bufer aun no existe o no coincide con el #ZDD.
static uint32_t VerticeEnVb(PPCContext& ctx, uint8_t* base, const std::vector<uint32_t>& grupos, uint32_t v) {
  auto vale = [](uint32_t p) { return p >= 0x10000000u && p < 0xEFFFFF00u; };
  for (uint32_t g : grupos) {
    const uint32_t bytes = REX_LOAD_U32(g + 44), ini = REX_LOAD_U32(g + 48) - bytes;
    if (v < ini || v >= ini + bytes || (v - ini) % 44) continue;
    const uint32_t obj = REX_LOAD_U32(g + 40), vb = vale(obj) ? REX_LOAD_U32(obj + 28) : 0;
    if (!vale(vb)) return 0;
    auto metodo = [&](uint32_t desplaz) {
      PPCContext c = ctx;
      c.r1.u64 = ctx.r1.u32 - 0x200;
      c.r3.u64 = vb;
      const uint32_t fn = REX_LOAD_U32(REX_LOAD_U32(vb) + desplaz);
      [&](PPCContext& ctx) { REX_CALL_INDIRECT_FUNC(fn); }(c);
      return c.r3.u32;
    };
    const uint32_t datos = metodo(4);
    metodo(8);
    if (datos < 0x10000000u || datos > 0xFFF00000u) return 0;   // vista fisica: llega hasta 0xFFFFFFFF
    const uint32_t p = datos + (v - ini);
    for (uint32_t i = 0; i < 12; i += 4)
      if (REX_LOAD_U32(p + i) != REX_LOAD_U32(v + i)) return 0;
    return p;
  }
  return 0;
}
static void PasoCapas(PPCContext& ctx, uint8_t* base) {
  TickNieve();
  if (g_activa < 0) { TickClimaNativo(); return; }
  Alta& a = g_altas[size_t(g_activa - kSerie)];
  if (a.climas.empty()) TickClimaNativo();
  TickClimaIw(a);   // DS63: deja pedido el panel de clima/destellos/mosaico si el alta los declara
  if (a.nubes.empty() && a.mats.empty() && a.dinamicos.empty() && a.climas.empty() && a.destellos.empty() &&
      a.uvobjetos.empty() && !a.mosaico.on)
    return;
  static uint32_t zdd_vista = 0;
  static std::chrono::steady_clock::time_point t_ant;
  static int ticks = 0;
  static float pos_x = 0, pos_z = 0;   // posicion de la camara en el cuadro anterior (arrastre de las capas)
  static bool pos_hay = false;
  static std::vector<uint32_t> grupos;   // grupos de malla del #ZDD cargado
  const uint32_t zdd = REX_LOAD_U32(kG + 32);
  if (!zdd || zdd < 0x40000000u) return;
  if (zdd != zdd_vista) {   // escenario (re)cargado: se vuelven a buscar las firmas en el #ZDD
    zdd_vista = zdd;
    ticks = 0;
    pos_hay = false;
    size_t hallados = 0;
    std::map<std::vector<uint8_t>, const uint8_t*> vistas;   // losetas iguales (mar de 883): van en orden
    for (Nube& nb : a.nubes) {
      nb.guest = 0; nb.acc_u = nb.acc_v = 0; nb.off_x = nb.off_y = nb.off_z = 0; nb.en_vb = false;
      const uint8_t*& ini = vistas.try_emplace(nb.firma, base + zdd).first->second;
      const uint8_t* fin = base + zdd + nb.tam;
      const uint8_t* p = std::search(ini, fin, nb.firma.begin(), nb.firma.end());
      if (p != fin) { nb.guest = uint32_t(p - base); ini = p + 1; ++hallados; }
    }
    // El original recorta el mundo en el plano lejano (#MCF +0x14, aqui capa_ex) sobre un fondo dibujado antes; por eso
    // el degradado de la cupula se ve bajo el horizonte. Con la cupula a esa distancia, tapa el mar que hay detras.
    float radio[2] = {0, 0};   // [nubes, cupula]
    for (const Nube& nb : a.nubes)
      for (uint32_t i = 0; nb.guest && nb.Fondo() && i < nb.n; ++i)
        radio[nb.Cupula()] = std::max(radio[nb.Cupula()], std::hypot(LeeFl(nb.guest + 44 * i), LeeFl(nb.guest + 44 * i + 8)));
    const bool encoger = a.capa_ex > 1000.f && radio[1] > a.capa_ex;
    for (Nube& nb : a.nubes) {
      const float r = radio[nb.Cupula()];
      nb.k = encoger && nb.Fondo() && r > a.capa_ex ? a.capa_ex * (nb.Cupula() ? 1.f : 0.97f) / r : 1.f;
    }
    if (encoger) REXLOG_INFO("dbz3 escenarios: capas: cupula {:.0f} y nubes {:.0f} al plano lejano {:.0f}", radio[1], radio[0], a.capa_ex);
    size_t mat_hallados = 0;
    uint32_t tam_zdd = 0;   // el #ZDD del alta: el mayor de los tramos que dan las firmas de las nubes
    for (const Nube& nb : a.nubes) tam_zdd = std::max(tam_zdd, nb.tam);
    grupos.clear();
    for (uint32_t g = zdd; tam_zdd >= 64 && g < zdd + tam_zdd - 64; g += 4) {
      const uint32_t bytes = REX_LOAD_U32(g + 44), fin_v = REX_LOAD_U32(g + 48), mats = REX_LOAD_U32(g + 32);
      if (bytes && bytes % 44 == 0 && bytes < tam_zdd && fin_v > g && fin_v < zdd + tam_zdd && fin_v - g > bytes &&
          mats > g && mats < fin_v - bytes)
        grupos.push_back(g);
    }
    for (Material& m : a.mats) {
      m.guest = 0; m.t = 0;
      if (!tam_zdd) continue;   // sin tamaño del #ZDD no se busca (no se lee fuera de la memoria del guest)
      const uint8_t* ini = base + zdd;
      const uint8_t* fin = ini + tam_zdd;
      const uint8_t* p = std::search(ini, fin, m.firma.begin(), m.firma.end());
      if (p != fin) { m.guest = uint32_t(p - base); ++mat_hallados; }
    }
    // EU 0x1E2ED0 Stage_CreateAnimUVObject: el objeto UV es la entrada (0,1); si stage.toml trae la firma de sus
    // ventanas (16 B) se localizan en el #ZDD cargado para aplicarles la deriva. Sin firma no se toca ningun vertice
    // (el modelo no viaja en el alta o lo pinta su minijuego) y se avisa una vez.
    for (ObjetoUv& o : a.uvobjetos) {
      o.guest = 0;
      o.tiempo = 0;
      std::memset(o.estado, 0, sizeof(o.estado));
      std::memset(o.aplicado_u, 0, sizeof(o.aplicado_u));
      std::memset(o.aplicado_v, 0, sizeof(o.aplicado_v));
      if (!o.firma.empty() && tam_zdd) {
        const uint8_t* ini = base + zdd;
        const uint8_t* fin = ini + tam_zdd;
        const uint8_t* p = std::search(ini, fin, o.firma.begin(), o.firma.end());
        if (p != fin) o.guest = uint32_t(p - base);
      }
      o.zdd = zdd;
      if (!o.guest && !o.avisado) {
        o.avisado = true;
        REXLOG_INFO("dbz3 escenarios: objeto UV (entrada {}, {} canales) sin ventanas en el #ZDD: solo estado "
                    "(el modelo no viaja en el alta; lo pinta su minijuego si existe)",
                    o.entrada, o.canales.size());
      }
    }
    // EU 0x1DEF90 Stage_ProcessDynamicObjects: el original recorre el tramo de dinamicos [+0x88,+0x90) de la
    // parte cargada y crea cada uno con s_Dynamic (0x1DED90: MapLoader + su lista UV). En el alta del port esos
    // objetos NO viajan: se quedan fuera a proposito y los pinta su minijuego (900/33 -> iw_minijuegos.cpp;
    // 881/883 -> iw_mini_vuelo.cpp). Aqui solo se registran/avisan (sustitucion, no se crea un nodo PS2).
    for (const Dinamico& d : a.dinamicos)
      REXLOG_INFO("dbz3 escenarios: objeto dinamico '{}' (modelo {}, rejilla {}) en ({:.1f}, {:.1f}, {:.1f})", d.nombre,
                  d.modelo, d.rejilla, d.x, d.y, d.z);
    REXLOG_INFO("dbz3 escenarios: capas: {} de {} partes de cielo/nubes, {} de {} materiales, {} dinamicos; animacion UV "
                "del #MTA: '{}' (si el modelo no viaja en el alta la pinta su minijuego)",
                hallados, a.nubes.size(), mat_hallados, a.mats.size(), a.dinamicos.size(), a.uvanim);
    t_ant = std::chrono::steady_clock::now();
    return;
  }
  const auto ahora = std::chrono::steady_clock::now();
  const float dt = std::min(0.25f, std::chrono::duration<float>(ahora - t_ant).count());
  t_ant = ahora;
  if (dt <= 0.f) return;
  TickClima(a, dt);   // DS63: ClimateScript + Rain/SnowToTheGroundEffect + s_Sand_Dust
  // EU 0x1DDD80 Task_RunUpdateCallbacksFlag2800: pase de updates de los nodos con bits 0x2800. El objeto UV normal
  // (0x100) no entra en ese pase: lo actualiza el callback propio del nodo (Stage_AnimObjectUpdateUVScroll).
  PasarCallbacks2800(a, dt);
  // EU 0x1E2C60 Stage_AnimObjectUpdateUVScroll (callback de update del objeto 0x84000000): avanza tiempo, evalua los
  // canales #MTA y aplica la deriva UV a las ventanas del objeto. Antes no se hacia para los escenarios de combate;
  // las capas del #MCF de mas abajo son otro sistema (Node_ScrollBackgroundUV 0x306570).
  for (ObjetoUv& o : a.uvobjetos)
    if ((o.flags & 0x2800) != 0x2800) ActualizarObjetoUv(o, dt);
  // Desplazamiento de la camara desde el ultimo cuadro (el original pasa a Node_ScrollBackgroundUV el delta de la
  // camara, MgFly_UpdateStageByCameraDelta 0x366B10). La camara del juego esta en mgr+0x190 y la lee
  // dbz3::cine::LeerCamara (medida en cine.cpp): es la que usa el original en Stage_DrawCameraFollowModel
  // (0x1E2880: traslacion = (camara.x, 0, camara.z), leida de iRam0049ca70+0x244). Si no hay camara, se usa la X/Z
  // del luchador 0 como respaldo (la camara del port le sigue). El segundo pase del cuadro ve la misma posicion y
  // su delta es 0.
  const uint32_t mgr_cam = REX_LOAD_U32(kMgrPtr);
  bool cam_hay = mgr_cam != 0;
  float cam_x = 0.0f, cam_y = 0.0f, cam_z = 0.0f;
  float ojo_cam[3], mira_cam[3];
  // solIWX: candidato apagado. En la intro mgr+0x190 permanece en (0,13,50),
  // pero el dibujo usa la pose local seleccionada por mgr+612 (igual que la
  // sonda de intro). Leer aquella cache inmoviliza el cielo mientras viaja el ojo.
  // Solo prueba explicita: no declara paridad del dibujo/UV originales de IW.
  static const bool probar_camara_intro = [] {
    const char* p = std::getenv("DBZ3_TEST_IWX_FONDO_CAMARA");
    const char* s = std::getenv("DBZ3_TEST_INTRO_SONDA");
    return p && s && std::strcmp(p, "1") == 0 && std::strcmp(s, "1") == 0;
  }();
  bool pose_intro = false;
  if (probar_camara_intro && cam_hay && REX_LOAD_U32(mgr_cam + kEstadoCombate) == 1 &&
      REX_LOAD_U32(mgr_cam + 548) == 7) {
    const uint32_t p = REX_LOAD_U32(mgr_cam + 612);
    if (p >= mgr_cam && uint64_t(p) + 64 <= uint64_t(mgr_cam) + 36000) {
      const float x = LeeFl(p), z = LeeFl(p + 8);
      if (std::isfinite(x) && std::isfinite(z)) {
        cam_x = x; cam_z = z; pose_intro = true;
      }
    }
  }
  // B5 23/12: mgr+0x190 es la ENTRADA de la mezcla de B3; el vuelo, los minijuegos y la intro dibujan con otra vista.
  // El original usa la camara del dibujo: ojo = -R^T t de la vista del ultimo cuadro.
  float vm[16], vfov = 0.0f;
  if (!pose_intro && cam_hay && dbz3::iwmini::CamaraDelRenderIw(vm, &vfov)) {
    const float ex = -(vm[12] * vm[0] + vm[13] * vm[1] + vm[14] * vm[2]);
    const float ey = -(vm[12] * vm[4] + vm[13] * vm[5] + vm[14] * vm[6]);
    const float ez = -(vm[12] * vm[8] + vm[13] * vm[9] + vm[14] * vm[10]);
    if (std::isfinite(ex) && std::isfinite(ey) && std::isfinite(ez) && (ex != 0.0f || ey != 0.0f || ez != 0.0f))
      cam_x = ex, cam_y = ey, cam_z = ez, pose_intro = true;
  }
  if (!pose_intro && cam_hay && dbz3::cine::LeerCamara(base, ojo_cam, mira_cam) &&
      (ojo_cam[0] != 0.0f || ojo_cam[1] != 0.0f || ojo_cam[2] != 0.0f)) {   // ojo sin inicializar: al respaldo
    cam_x = ojo_cam[0], cam_y = ojo_cam[1], cam_z = ojo_cam[2];
  } else if (!pose_intro && cam_hay) {
    cam_x = LeeFl(mgr_cam + 2096 + 64);
    cam_z = LeeFl(mgr_cam + 2096 + 72);
  }
  float dx = 0, dz = 0;
  if (a.arrastre && cam_hay) {
    if (pos_hay) { dx = cam_x - pos_x; dz = cam_z - pos_z; }
    pos_x = cam_x; pos_z = cam_z; pos_hay = true;
  }
  auto envolver = [](float& d, float ext) {   // for (; ext*0.5 <= d; d -= ext); for (; d < -ext*0.5; d += ext);
    if (!(ext > 1e-6f) || !std::isfinite(d)) { d = 0; return; }
    int guarda = 0;
    while (d >= ext * 0.5f && guarda++ < 256) d -= ext;
    while (d < -ext * 0.5f && guarda++ < 256) d += ext;
  };
  if (a.capa_flags & 1) envolver(dx, a.capa_ex);
  if (a.capa_flags & 2) envolver(dz, a.capa_ey);
  static const float mult = std::getenv("DBZ3_NUBES_MULT") ? float(std::atof(std::getenv("DBZ3_NUBES_MULT"))) : 1.f;   // PRUEBAS: acelera la deriva para verla en capturas
  // EU 0x306570 Node_ScrollBackgroundUV: avanza el estado UV de las capas del #MCF (base por cuadro + arrastre por
  // unidad de camara), envolviendo en [0,1) y recortando el arrastre a la extension si el flag del #MCF lo pide. El
  // original lleva el estado en iRam0049cdb8+0x5f0 (8 capas) y lo aplica al dibujar el fondo; el port lo aplica a
  // las ventanas (UV +36/+40) de las partes de cielo/nubes del #ZDD, que es lo mismo que ve la GPU.
  // La animacion UV POR OBJETO con #MTA (EU 0x1DD4F0 Anim_StepUvAnim: UvAnim_EvalAllChannels avanza el tiempo y
  // los canales 4/5 dan du/dv) NO se hace aqui: el modelo del geiser (900) y la casa del vuelo (881/883) no viajan
  // en el alta y los pinta su minijuego (iw_minijuegos.cpp LeerUvMta / iw_mini_vuelo.cpp LeerDerivasMta). El original
  // suma la base una vez por actualizacion con el delta de cuadro fRam004db2c4; aqui se usa el mismo delta del
  // gestor (mgr+0x8b80, 1.0 a 60 Hz), asi el avance es por cuadro del juego y no por segundos del port.
  size_t pasadas = 0;
  for (Nube& nb : a.nubes) {
    if (!nb.guest) continue;
    if (!nb.en_vb) {
      const uint32_t p = VerticeEnVb(ctx, base, grupos, nb.guest);
      if (!p) {
        if (ticks == 120) REXLOG_WARN("dbz3 escenarios: capas: una parte de cielo/nubes sin bufer de la GPU: queda quieta");
        continue;
      }
      nb.guest = p;
      nb.en_vb = true;
      for (uint32_t i = 0; nb.k != 1.f && i < 3 * nb.n; ++i) {
        const uint32_t o = p + 44 * (i / 3) + 4 * (i % 3);
        const float v = LeeFl(o);   // la fila de abajo (y = -1689) cierra la cupula: se hunde para no tapar el mar cercano
        REX_STORE_U32(o, std::bit_cast<uint32_t>(v * nb.k * (nb.Cupula() && i % 3 == 1 && v < -1000.f ? 10.f : 1.f)));
      }
      ++pasadas;
    }
    float bu = nb.du, bv = nb.dv, px = nb.px, py = nb.py;
    if (nb.capa >= 0 && nb.capa < int(a.capas.size())) {   // capa del #MCF (converter v20)
      const Capa& c = a.capas[size_t(nb.capa)];
      bu = c.u; bv = c.v; px = c.px; py = c.py;
    }
    float du = (bu + px * dx) * 60.f * dt * mult, dv = (bv + py * dz) * 60.f * dt * mult;
    nb.acc_u += du; nb.acc_v += dv;                        // estado en [0,1), como los while del original
    while (nb.acc_u >= 1.f) { du -= 1.f; nb.acc_u -= 1.f; }   // (la textura se repite con periodo 1)
    while (nb.acc_v >= 1.f) { dv -= 1.f; nb.acc_v -= 1.f; }
    while (nb.acc_u < 0.f) { du += 1.f; nb.acc_u += 1.f; }
    while (nb.acc_v < 0.f) { dv += 1.f; nb.acc_v += 1.f; }
    // EU 0x1E2750 Stage_UpdateUVScroll
    // EU 0x1E29A0 Stage_UpdateUVScroll2
    // Por cada registro de canal de 16 B del objeto ([1] canal 6..13,
    // [2] du entero, [3] dv entero, l.184806-184847) suma al estado del canal `(float)du * fRam004db2c4` y
    // `(float)dv * fRam004db2c4`, con envoltura 1 -> 0 y < 0 -> 1 (`if (1.0 < u) u = 0; else if (u < 0.0) u = 1.0`),
    // y luego Anim_StepUvAnim si el objeto tiene animacion.
    // EU 0x1E29A0 Stage_UpdateUVScroll2 (cielo): identico al de suelo (l.184849-184890) para el canal del objeto 1.
    // Aqui el incremento sale de la capa del #MCF (Node_ScrollBackgroundUV 0x306570 lo deja en su estado) y se aplica
    // a las ventanas de la parte con 60*dt (el mismo avance que fRam004db2c4=1 a 60 Hz); la envoltura es la misma
    // (los `while` repiten el `if` del original hasta dejarlo en [0,1)). DIFIERE LUNA_ESCEN2_0 (estructura, ver
    // informe DS64): no se recorre la lista de registros de canal ni su mascara 0x3C00 (el stage.toml ya asigna una
    // capa por parte), Anim_StepUvAnim lo llevan los minijuegos que pintan esos modelos y el delta +0x8b80 es del
    // gestor de IW, no del de B3. [H] que la lista de registros de 16 B del original sea exactamente el #MCF: no
    // esta demostrado (ver ESCENARIOS.md §15).
    for (uint32_t i = 0; i < nb.n; ++i) {
      const uint32_t o = nb.guest + 44 * i + 36;
      float u, v;
      uint32_t b0 = REX_LOAD_U32(o), b1 = REX_LOAD_U32(o + 4);
      std::memcpy(&u, &b0, 4); std::memcpy(&v, &b1, 4);
      u += du; v += dv;
      std::memcpy(&b0, &u, 4); std::memcpy(&b1, &v, 4);
      REX_STORE_U32(o, b0); REX_STORE_U32(o + 4, b1);
    }
    // EU 0x306320 Node_DrawBackgroundLayers (el dibujo de los minijuegos): las DOS capas de fondo, cielo y nubes, van con
    // la misma matriz, centradas en la camara: (camara.x, 0, camara.z), y tambien en altura si el #MCF lleva el bit 8.
    // Sus ventanas estan centradas en el origen del campo, asi que lo que se suma es la camara entera, no lo recorrido
    // desde la carga: en el vuelo se empieza en (11000, 11000) y las nubes, quietas en el origen, se veian cortadas.
    if (nb.Fondo() && cam_hay) {
      const float des_y = (a.capa_flags & 8) ? cam_y : 0.0f;
      const float ddx = cam_x - nb.off_x, ddy = des_y - nb.off_y, ddz = cam_z - nb.off_z;
      if (ddx != 0.0f || ddy != 0.0f || ddz != 0.0f) {
        for (uint32_t i = 0; i < nb.n; ++i) {
          const uint32_t o = nb.guest + 44 * i;   // ventana del #AWO: +0 x, +4 y, +8 z
          const float dd[3] = {ddx, ddy, ddz};
          for (uint32_t e = 0; e < 3; ++e) REX_STORE_U32(o + 4 * e, std::bit_cast<uint32_t>(LeeFl(o + 4 * e) + dd[e]));
        }
        nb.off_x = cam_x, nb.off_y = des_y, nb.off_z = cam_z;
      }
    }
  }
  if (pasadas) REXLOG_INFO("dbz3 escenarios: capas: {} partes de cielo/nubes pasan al bufer de la GPU ({} grupos)", pasadas, grupos.size());
  // EU 0x1DD590 Anim_StepMaterialAnim: avanza la pista de material con bucle. El original aplica el cuadro con
  // FUN_0013bdf0, suma `velocidad * fRam004db2c4` (piVar1[5]) y vuelve a 0 al llegar al ultimo cuadro del bloque;
  // EU 0x13BDF0 FUN_0013bdf0 NO es este avance: recorre las entradas de un bloque de animacion y mapea cada indice
  // de hueso mediante FUN_001370A0 al indice almacenado en +0x0E. El port de escenario solo interpola claves RGBA;
  // el mapeo de huesos pertenece al motor de animacion y no se reproduce aqui.
  // el stage.toml del port solo lleva el bucle (`material`/`matclave`), asi que avanza 60*dt claves/s (una por
  // cuadro a 60 Hz) e interpola.
  // Los 9 campos de IW NO traen pista de material (su bloque de animacion esta en la tabla del escenario,
  // 0x4DB280+0x1C, no en el paquete del campo): con estos campos el bucle no hace nada (ver informe DS58).
  for (Material& m : a.mats) {
    if (!m.guest || m.claves.empty()) continue;
    m.t += 60.f * dt;
    while (m.frames && m.t >= float(m.frames)) m.t -= float(m.frames);
    const MatClave* ka = &m.claves.front();
    const MatClave* kb = ka;
    for (const MatClave& k : m.claves) {
      if (float(k.f) <= m.t) ka = &k;
      if (float(k.f) >= m.t) { kb = &k; break; }
      kb = &k;
    }
    const float tt = kb->f > ka->f ? (m.t - float(ka->f)) / float(kb->f - ka->f) : 1.f;
    uint32_t rgba = 0;
    for (int c = 0; c < 4; ++c) {
      const float a0 = float((ka->rgba >> (8 * c)) & 0xFF), a1 = float((kb->rgba >> (8 * c)) & 0xFF);
      const uint32_t v = uint32_t(std::clamp(a0 + (a1 - a0) * tt, 0.0f, 255.0f) + 0.5f) & 0xFF;
      rgba |= v << (8 * c);
    }
    REX_STORE_U32(m.guest, rgba);   // color del material HD (primer campo del registro de 0x50 B, amo2awo.py)
  }
  if (++ticks == 1 || ticks == 61 || ticks == 301) {   // medida: UV de la 1.a ventana de la 1.a parte en cuadros conocidos
    for (const Nube& nb : a.nubes) if (nb.guest) {
      float u, v;
      uint32_t b0 = REX_LOAD_U32(nb.guest + 36), b1 = REX_LOAD_U32(nb.guest + 40);
      std::memcpy(&u, &b0, 4); std::memcpy(&v, &b1, 4);
      REXLOG_INFO("dbz3 escenarios: nubes: tick {} uv = ({:.5f}, {:.5f}) acc = ({:.5f}, {:.5f})", ticks, u, v, nb.acc_u, nb.acc_v);
      break;
    }
  }
}
// ---------------------------------------------------------------------------------------------------------------------
// DS73 26/10: FISICA SECUNDARIA (cadenas de huesos y tela) de IW. Las auditorias LUNA_SESC2/3/4 devolvieron a falta
// 0x261DB0 PhysGroup_Update, 0x260020 Cloth_UpdateObject, 0x261770 BoneChain_Update, 0x261BF0 BoneChain_WarmUpGroup,
// 0x265700 Cloth_SimulateStep, 0x261480 BoneChain_UpdateRoot, 0x2615D0 BoneChain_UpdateAllSegments,
// 0x261870 BoneChain_ResetPose y 0x262F30 Skel_ApplyChainForBone.
// Se traduce el ALGORITMO COMPLETO con los datos que el original usa (grupo, cadenas, telas, esferas y huesos): la
// estructura de control, el orden de llamadas, las constantes y las formulas salen del decomp. Los parametros de
// cada cadena/tela salen del modelo de IW, que no viaja en las altas de B3 (no hay descriptor de fisica en el #ZDD):
// por eso el bloque queda como motor listo para que el dueno de ps2_modelo/anim_iw lo alimente con esos datos.
// [H] El llamante: en IW lo hace el update del modelo (0x280800 PhysGroup_Update(*(modelo+0x58))); el port usa los
// modelos de B3, que no traen grupos de fisica. Sin ese dato no se puede mover un hueso real sin inventarlo.
// ---------------------------------------------------------------------------------------------------------------------
namespace {

inline ps2::V3 V3Suma(const ps2::V3& a, const ps2::V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline ps2::V3 V3Resta(const ps2::V3& a, const ps2::V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline ps2::V3 V3Escala(const ps2::V3& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float V3Punto(const ps2::V3& a, const ps2::V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline ps2::V3 V3Cruza(const ps2::V3& a, const ps2::V3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float V3Largo(const ps2::V3& a) { return std::sqrt(V3Punto(a, a)); }
inline ps2::V3 V3Normal(const ps2::V3& a) {
  const float l = V3Largo(a);
  return l > 1e-6f ? V3Escala(a, 1.0f / l) : ps2::V3{0, 1, 0};
}
inline ps2::V3 Traslacion(const ps2::M34& m) { return {m.m[3], m.m[7], m.m[11]}; }
inline ps2::M34 Identidad() { return ps2::M34{}; }

// Matriz de un segmento: origen en `cabeza`, eje Z hacia la punta (el original construye la matriz con dos vectores,
// FUN_0013c690/FUN_0013c0c0, y deja la punta en la columna de traslacion).
ps2::M34 MatrizSegmento(const ps2::V3& cabeza, const ps2::V3& cola, const ps2::V3& arriba) {
  const ps2::V3 f = V3Normal(V3Resta(cola, cabeza));
  ps2::V3 r = V3Cruza(arriba, f);
  if (V3Largo(r) < 1e-5f) r = V3Cruza(ps2::V3{1, 0, 0}, f);
  r = V3Normal(r);
  const ps2::V3 u = V3Cruza(f, r);
  ps2::M34 m;
  m.m[0] = r.x; m.m[1] = r.y; m.m[2] = r.z; m.m[3] = cabeza.x;
  m.m[4] = u.x; m.m[5] = u.y; m.m[6] = u.z; m.m[7] = cabeza.y;
  m.m[8] = f.x; m.m[9] = f.y; m.m[10] = f.z; m.m[11] = cabeza.z;
  return m;
}

// Esqueleto minimo para resolver el mundo de un hueso por su cadena de padres (Skel_ApplyChainForBone).
struct HuesoRig {
  int padre = -1;
  ps2::M34 local;          // hueso local (reposo/pose)
};
struct EsqueletoRig {
  std::vector<HuesoRig> huesos;
  std::vector<ps2::M34> mundo;
  bool calculado = false;
  void Calcular() {
    mundo.assign(huesos.size(), Identidad());
    for (size_t i = 0; i < huesos.size(); ++i) {
      const int p = huesos[i].padre;
      mundo[i] = (p >= 0 && size_t(p) < i) ? mundo[size_t(p)] * huesos[i].local : huesos[i].local;
    }
    calculado = true;
  }
  ps2::M34 Mundo(int h) {
    if (!calculado || mundo.size() != huesos.size()) Calcular();
    return (h >= 0 && size_t(h) < mundo.size()) ? mundo[size_t(h)] : Identidad();
  }
};

struct EsferaFisica {
  ps2::V3 centro;
  float radio = 0.0f;
};
struct SegmentoCadena {
  int hueso = -1;
  ps2::M34 actual, anterior;   // matrices del segmento (0x00 y 0x40 del original)
  ps2::V3 cabeza, cola, velocidad, ancla;
  float largo = 1.0f, largo_min = 0.0f, largo_max = 1.0f, flex = 0.5f;
};
struct ParametrosCadena {
  float gravedad = 0.0f;       // +0x5C: el original aplica gravedad * -0.027222225
  float limite = 0.0f;         // +0x50: magnitud del desplazamiento permitido
  ps2::V3 minimo{0, 0, 0};     // +0x30 (limite inferior por eje)
  ps2::V3 maximo{0, 0, 0};     // +0x40 (limite superior por eje)
  uint32_t flags = 0;          // +0x18 (0x10 = usar la raiz, 0x20 = sin limites, 1/2/4 = ejes fijos)
};
struct CadenaFisica {
  int esqueleto = 0;                       // indice del esqueleto del modelo
  std::vector<SegmentoCadena> segmentos;   // +0x1E numero de segmentos
  ParametrosCadena params;
  std::vector<EsferaFisica> esferas;       // +0x7C / +0x78 (esferas de colision de la cadena)
  bool usa_raiz = false;                   // bit 0x10 de params.flags
};

struct ParticulaTela {
  ps2::V3 p, v, n;
  float u = 0, vv = 0;
  bool fija = false;
  float radio = 0.0f;
};
struct MuelleTela { int a = 0, b = 0; float largo_max = 0.0f; };
struct TelaFisica {
  int ancho = 0, alto = 0;
  std::vector<ParticulaTela> p;
  std::vector<MuelleTela> muelles;
  std::vector<EsferaFisica> esferas;
  ps2::V3 gravedad{0, 0, 0};   // +0x70 (direccion * fuerza)
  float suelo = -1e30f;        // +0x74
  int pasos = 1;               // DAT_70000068 (iteraciones del paso)
  int esqueleto = -1;          // modelo al que va cosida (opcional)
  std::vector<int> huesos;     // hueso de cada ancla
  std::vector<ps2::V3> anclas; // +0x0C de cada punto (matriz del hueso al que va cosido)
};
struct GrupoFisico {
  std::vector<CadenaFisica> cadenas;   // +0x00, numero en +0x2C
  std::vector<TelaFisica> telas;       // +0x28, numero en +0x2E
  std::vector<EsqueletoRig> esqueletos;
  bool calentar = false;               // byte +0x41 (BoneChain_SetFlag41)
};

void Cloth_CollideWithSpheres(TelaFisica& t);
void Cloth_IntegrateParticles(TelaFisica& t);
void Cloth_ConstrainSpringLengths(TelaFisica& t);
void Cloth_ComputeVertexNormals(TelaFisica& t);
void Cloth_SimulateStep(TelaFisica& t);

// EU 0x262F30 Skel_ApplyChainForBone: devuelve la matriz mundo del hueso aplicando su cadena de padres.
ps2::M34 Skel_ApplyChainForBone(EsqueletoRig& esq, int hueso) { return esq.Mundo(hueso); }

// Escritura de la matriz del hueso (lo que el original hace al final de BoneChain_BuildSegmentMatrix: deja la
// matriz del segmento en el hueso del modelo).
void EscribirHueso(EsqueletoRig& esq, int hueso, const ps2::M34& m) {
  if (hueso >= 0 && size_t(hueso) < esq.huesos.size()) {
    if (esq.mundo.size() != esq.huesos.size()) esq.Calcular();
    esq.mundo[size_t(hueso)] = m;
  }
}

// EU 0x261870 BoneChain_ResetPose: cero velocidades y cada segmento a la pose actual del hueso (matriz + matriz de
// reposo). El original copia la matriz del hueso (l.278120-278190) y limpia los acumuladores.
void BoneChain_ResetPose(CadenaFisica& c, EsqueletoRig& esq) {
  for (SegmentoCadena& s : c.segmentos) {
    const ps2::M34 m = Skel_ApplyChainForBone(esq, s.hueso);
    s.actual = s.anterior = m;
    s.cabeza = Traslacion(m);
    s.cola = V3Suma(s.cabeza, V3Escala(ps2::V3{m.m[8], m.m[9], m.m[10]}, s.largo));
    s.velocidad = {0, 0, 0};
    s.ancla = s.cabeza;
  }
}

// EU 0x2608D0 BoneChain_CollideWithSpheres: empuja la punta fuera de las esferas y reconstruye la matriz.
void BoneChain_CollideWithSpheres(CadenaFisica& c, SegmentoCadena& s) {
  for (const EsferaFisica& e : c.esferas) {
    const ps2::V3 d = V3Resta(s.cola, e.centro);
    const float dist = V3Largo(d);
    if (dist < e.radio && dist > 1e-5f) s.cola = V3Suma(e.centro, V3Escala(d, e.radio / dist));
  }
}

// EU 0x260AF0 BoneChain_ApplyGravityOffset: gravedad e inercia del segmento; el original usa la direccion del hueso
// padre y la escala de dibujo (params+0x50).
void BoneChain_ApplyGravityOffset(const CadenaFisica& c, const ps2::V3& padre_dir, ps2::V3& v) {
  if (c.params.limite <= 0.0f) return;
  v = V3Suma(v, V3Escala(padre_dir, c.params.gravedad * -0.027222225f));
}

// EU 0x260F60 BoneChain_UpdateSegment: simula un segmento. `copiar` = primer pase del original (copia la pose del
// hueso si la matriz cambio). Respeta los limites por eje (params+0x30/+0x40) y el factor de flex (params+0x54).
void BoneChain_UpdateSegment(GrupoFisico& g, CadenaFisica& c, SegmentoCadena& s, bool copiar,
                             const ps2::V3* cabeza = nullptr) {
  if (copiar) {
    s.anterior = s.actual;
    s.anterior.m[3] = s.cabeza.x; s.anterior.m[7] = s.cabeza.y; s.anterior.m[11] = s.cabeza.z;
  }
  EsqueletoRig& esq = g.esqueletos[size_t(c.esqueleto)];
  const ps2::M34 hueso = Skel_ApplyChainForBone(esq, s.hueso);
  s.cabeza = cabeza ? *cabeza : Traslacion(hueso);
  ps2::V3 arriba{hueso.m[4], hueso.m[5], hueso.m[6]};
  ps2::V3 dir = V3Resta(s.cola, s.cabeza);
  if (V3Largo(dir) < 1e-5f) dir = ps2::V3{hueso.m[8], hueso.m[9], hueso.m[10]};
  ps2::V3 destino = V3Suma(s.cola, V3Escala(dir, s.flex));
  BoneChain_ApplyGravityOffset(c, V3Normal(dir), destino);
  // Limites del hueso (el original los aplica eje a eje solo si el flag correspondiente esta encendido).
  if (!(c.params.flags & 0x20)) {
    if (c.params.flags & 1) destino.x = std::clamp(destino.x, s.cabeza.x + c.params.minimo.x, s.cabeza.x + c.params.maximo.x);
    if (c.params.flags & 2) destino.y = std::clamp(destino.y, s.cabeza.y + c.params.minimo.y, s.cabeza.y + c.params.maximo.y);
    if (c.params.flags & 4) destino.z = std::clamp(destino.z, s.cabeza.z + c.params.minimo.z, s.cabeza.z + c.params.maximo.z);
  }
  float l = V3Largo(V3Resta(destino, s.cabeza));
  const float maxl = s.largo_max > 0.0f ? s.largo_max : s.largo;
  const float minl = s.largo_min > 0.0f ? s.largo_min : 0.0f;
  l = std::clamp(l, minl, maxl);
  s.cola = V3Suma(s.cabeza, V3Escala(V3Normal(V3Resta(destino, s.cabeza)), l));
  BoneChain_CollideWithSpheres(c, s);
  s.actual = MatrizSegmento(s.cabeza, s.cola, arriba);
  EscribirHueso(esq, s.hueso, s.actual);
  s.velocidad = V3Resta(s.cola, s.ancla);
  s.ancla = s.cola;
}

// EU 0x261480 BoneChain_UpdateRoot: ancla cada segmento al hueso y actualiza desde la raiz (solo el primer
// segmento recibe el empuje; los demas siguen la cadena). El original guarda los globales de la cadena y llama a
// BoneChain_UpdateSegment (l.277810-277897).
void BoneChain_UpdateRoot(GrupoFisico& g, CadenaFisica& c) {
  if (c.esqueleto < 0 || size_t(c.esqueleto) >= g.esqueletos.size()) return;
  EsqueletoRig& esq = g.esqueletos[size_t(c.esqueleto)];
  for (SegmentoCadena& s : c.segmentos) s.ancla = Traslacion(Skel_ApplyChainForBone(esq, s.hueso));
  if (c.segmentos.empty()) return;
  BoneChain_UpdateSegment(g, c, c.segmentos.front(), false);
  for (size_t i = 1; i < c.segmentos.size(); ++i) {
    const ps2::V3 cabeza = c.segmentos[i - 1].cola;
    BoneChain_UpdateSegment(g, c, c.segmentos[i], false, &cabeza);
  }
}

// EU 0x2615D0 BoneChain_UpdateAllSegments: recalcula el ancla de todos los segmentos desde sus huesos y despues
// recorre la cadena (cada segmento cuelga del anterior). l.277903-278012.
void BoneChain_UpdateAllSegments(GrupoFisico& g, CadenaFisica& c) {
  if (c.esqueleto < 0 || size_t(c.esqueleto) >= g.esqueletos.size()) return;
  EsqueletoRig& esq = g.esqueletos[size_t(c.esqueleto)];
  for (SegmentoCadena& s : c.segmentos) {
    s.cabeza = Traslacion(Skel_ApplyChainForBone(esq, s.hueso));
    s.ancla = s.cabeza;
  }
  if (c.segmentos.empty()) return;
  BoneChain_UpdateSegment(g, c, c.segmentos.front(), false);
  for (size_t i = 1; i < c.segmentos.size(); ++i) {
    const ps2::V3 cabeza = c.segmentos[i - 1].cola;
    BoneChain_UpdateSegment(g, c, c.segmentos[i], false, &cabeza);
  }
}

// EU 0x261770 BoneChain_Update: si la escala es 0 o el juego esta pausado (o `copiar`), copia la pose actual al
// modelo; si el flag 0x10 esta puesto actualiza solo la raiz; si no, toda la cadena. l.278014-278080.
void BoneChain_Update(GrupoFisico& g, CadenaFisica& c, bool copiar) {
  if (c.segmentos.empty()) return;
  if (copiar) {
    if (c.esqueleto >= 0 && size_t(c.esqueleto) < g.esqueletos.size())
      for (SegmentoCadena& s : c.segmentos) EscribirHueso(g.esqueletos[size_t(c.esqueleto)], s.hueso, s.actual);
    return;
  }
  if (c.params.flags & 0x10) BoneChain_UpdateRoot(g, c);
  else BoneChain_UpdateAllSegments(g, c);
  for (SegmentoCadena& s : c.segmentos) s.anterior = s.actual;
}

// EU 0x260020 Cloth_UpdateObject: sincroniza las anclas de la tela con sus huesos, copia luz/escala y da el paso de
// simulacion; despues escribe las dos matrices de ancla (l.276641-276752).
void Cloth_UpdateObject(GrupoFisico& g, TelaFisica& t) {
  if (t.p.empty()) return;
  if (!t.anclas.empty() && t.esqueleto >= 0 && size_t(t.esqueleto) < g.esqueletos.size()) {
    EsqueletoRig& esq = g.esqueletos[size_t(t.esqueleto)];
    for (size_t i = 0; i < t.anclas.size() && i < t.p.size(); ++i) {
      const int hueso = i < t.huesos.size() ? t.huesos[i] : -1;
      t.p[i].p = V3Suma(Traslacion(esq.Mundo(hueso)), t.anclas[i]);
      t.p[i].fija = true;
      t.p[i].v = {0, 0, 0};
    }
  }
  Cloth_SimulateStep(t);
}

// EU 0x265700 Cloth_SimulateStep: `pasos` veces (DAT_70000068) colision -> integracion -> muelles; despues normales.
// La scratchpad del original (0x70000000) solo es el area de trabajo del VU: aqui son vectores del host.
void Cloth_SimulateStep(TelaFisica& t) {
  const int pasos = std::max(1, t.pasos);
  for (int k = 0; k < pasos; ++k) {
    Cloth_CollideWithSpheres(t);
    Cloth_IntegrateParticles(t);
    Cloth_ConstrainSpringLengths(t);
  }
  Cloth_ComputeVertexNormals(t);
}

// EU 0x264F50 Cloth_ComputeVertexNormals: normal por vertice como suma de los productos vectoriales de las celdas.
void Cloth_ComputeVertexNormals(TelaFisica& t) {
  for (ParticulaTela& p : t.p) p.n = {0, 0, 0};
  for (int y = 0; y + 1 < t.alto; ++y)
    for (int x = 0; x + 1 < t.ancho; ++x) {
      const int i0 = y * t.ancho + x, i1 = i0 + 1, i2 = i0 + t.ancho, i3 = i2 + 1;
      const ps2::V3 a = V3Resta(t.p[size_t(i1)].p, t.p[size_t(i0)].p);
      const ps2::V3 b = V3Resta(t.p[size_t(i2)].p, t.p[size_t(i0)].p);
      const ps2::V3 n = V3Cruza(a, b);
      for (int i : {i0, i1, i2, i3}) t.p[size_t(i)].n = V3Suma(t.p[size_t(i)].n, n);
    }
  for (ParticulaTela& p : t.p) p.n = V3Normal(p.n);
}

// EU 0x265130 Cloth_ConstrainSpringLengths: si dos puntos se separan mas que el largo del muelle, el segundo se
// acerca (el primero queda fijo, como el original: solo mueve pauVar6).
void Cloth_ConstrainSpringLengths(TelaFisica& t) {
  for (const MuelleTela& m : t.muelles) {
    if (m.a < 0 || m.b < 0 || size_t(m.a) >= t.p.size() || size_t(m.b) >= t.p.size()) continue;
    ParticulaTela& a = t.p[size_t(m.a)];
    ParticulaTela& b = t.p[size_t(m.b)];
    const ps2::V3 d = V3Resta(b.p, a.p);
    const float dist = V3Largo(d);
    if (dist > m.largo_max && dist > 1e-5f) b.p = V3Suma(a.p, V3Escala(d, m.largo_max / dist));
  }
}

// EU 0x265230 Cloth_IntegrateParticles: v += gravedad; p += v; el original limpia la velocidad tras integrar y
// sujeta al suelo si el flag de dibujo 4 no esta puesto.
void Cloth_IntegrateParticles(TelaFisica& t) {
  const float dt = 1.0f / 60.0f;
  for (ParticulaTela& p : t.p) {
    if (p.fija) continue;
    p.v = V3Suma(p.v, V3Escala(t.gravedad, dt));
    p.p = V3Suma(p.p, V3Escala(p.v, dt));
    p.v = {0, 0, 0};   // el original limpia la velocidad tras integrar (l.281390)
    if (p.p.y < t.suelo) p.p.y = t.suelo;
  }
}

// EU 0x265320 Cloth_CollideWithSpheres: si la particula entra en una esfera la empuja a la superficie y anula su
// velocidad.
void Cloth_CollideWithSpheres(TelaFisica& t) {
  for (const EsferaFisica& e : t.esferas) {
    for (ParticulaTela& p : t.p) {
      if (p.fija) continue;
      const ps2::V3 d = V3Resta(p.p, e.centro);
      const float dist = V3Largo(d);
      if (dist < e.radio && dist > 1e-5f) {
        p.p = V3Suma(e.centro, V3Escala(d, e.radio / dist));
        p.v = {0, 0, 0};
      }
    }
  }
}

// EU 0x261FA0 PhysGroup_ResetPose: resetea la pose de todo el grupo (l.278544-278571). Recorre las cadenas
// (numero en el byte +0x2C del grupo, tabla en +0x00) llamando a BoneChain_ResetPose con el esqueleto de cada
// una, y despues las telas (numero en el byte +0x2E, tabla en +0x28) con Stub_Empty_260380, que en el original
// es un `return` sin cuerpo (0x260380): la tela no guarda pose que resetear. La llama el guion de escena
// (Cutscene_GotoLine 0x3424F0) al empezar la linea y el calentamiento del grupo (0x261BF0, que en el original
// lleva estos mismos dos bucles escritos dentro). Aqui la usan los dos: BoneChain_WarmUpGroup la llama en vez de
// repetir el codigo. El llamante del guion sigue [H]: el port no reproduce las lineas de cutscene de IW.
void PhysGroup_ResetPose(GrupoFisico& g) {
  for (CadenaFisica& c : g.cadenas)
    if (c.esqueleto >= 0 && size_t(c.esqueleto) < g.esqueletos.size())
      BoneChain_ResetPose(c, g.esqueletos[size_t(c.esqueleto)]);
  // Segundo bucle del original (+0x2E telas, l.278557-278568): llama a Stub_Empty_260380 (0x260380), que es un
  // `return` sin cuerpo. No hay nada que resetear por tela, asi que no se recorre.
}

// EU 0x261BF0 BoneChain_WarmUpGroup: escala de dibujo x3, reset de todas las cadenas, 16 pasos de update + tela y
// vuelta a la escala original. l.278327-278414.
void BoneChain_WarmUpGroup(GrupoFisico& g) {
  PhysGroup_ResetPose(g);   // 0x261FA0: el original escribe aqui los mismos dos bucles de reset
  for (CadenaFisica& c : g.cadenas) BoneChain_Update(g, c, false);
  for (TelaFisica& t : g.telas) Cloth_UpdateObject(g, t);
  for (int i = 0; i < 16; ++i) {
    for (CadenaFisica& c : g.cadenas) BoneChain_Update(g, c, true);
    for (TelaFisica& t : g.telas) Cloth_UpdateObject(g, t);
  }
}

// EU 0x261DB0 PhysGroup_Update: si el flag de recien enlazado (byte +0x41) esta a 0, actualiza cadenas y telas; si
// esta a 1, lo limpia y hace el calentamiento del grupo. l.278416-278460.
void PhysGroup_Update(GrupoFisico& g) {
  if (g.calentar) {
    g.calentar = false;
    BoneChain_WarmUpGroup(g);
    return;
  }
  for (CadenaFisica& c : g.cadenas) BoneChain_Update(g, c, false);
  for (TelaFisica& t : g.telas) Cloth_UpdateObject(g, t);
}

}  // namespace

}  // namespace dbz3::escenarios

// Lo llama el gancho de dibujo del escenario (clima.cpp, sub_820C2058): pisa la camara con la del cuadro de la escena.
void dbz3::escenarios::AplicarCamaraEscena(uint8_t* base) {
  if (g_esc.activa) {   // red de seguridad: si la pelea acabo sin que la comprobacion lo viera, el marcador y los mandos vuelven
    const uint32_t m = REX_LOAD_U32(kMgrPtr);
    if (!m || REX_LOAD_U32(m + kEstadoCombate) != 4) {
      TerminarEscena("cortada (dibujo)");
      return;
    }
  }
  if (!g_esc_cam.load()) return;
  if (!g_esc.paso_guest) g_esc_dibujos.fetch_add(1);   // camino previo; el candidato no cuenta dibujos
  dbz3::cine::Camara(base, g_esc_ojo, g_esc_obj, g_esc_giro);
  const uint32_t mgr = REX_LOAD_U32(kMgrPtr);
  if (mgr && g_esc_fov > 0.05f) {
    uint32_t u;
    std::memcpy(&u, &g_esc_fov, 4);
    REX_STORE_U32(mgr + 0x1C4, u);
  }
}

void dbz3::escenarios::AplicarCamaraB2AntesDelDibujo(uint8_t* base) {
  if(!g_b2_motor.activo&&!dbz3::net::Session::Get().active())g_b2_motor.solar.CamaraPrueba(base);
  if(!g_b2_motor.activo||!g_esc_cam.load()||dbz3::net::Session::Get().active())return;
  const uint32_t mgr=REX_LOAD_U32(kMgrPtr);if(mgr!=g_b2_motor.mgr)return;
  uint32_t p=REX_LOAD_U32(mgr+0x264);
  if(p<0x82000000u||p>=0x83000000u)p=REX_LOAD_U32(mgr+0x260);
  if(p<0x82000000u||p>=0x83000000u)p=mgr+0x190;
  for(unsigned i=0;i<3;++i) {
    B2MotorHD::Fl(base,p+4*i,g_esc_ojo[i]);B2MotorHD::Fl(base,p+16+4*i,g_esc_obj[i]);
  }
  B2MotorHD::Fl(base,p+12,1);B2MotorHD::Fl(base,p+28,1);
  B2MotorHD::Fl(base,p+0x30,g_esc_giro);B2MotorHD::Fl(base,p+0x34,g_esc_fov);
  REX_STORE_U32(p+0x38,REX_LOAD_U32(p+0x38)|1u);
  g_b2_motor.MedirTraza("antes_dibujo",p);
}
bool dbz3::escenarios::EscenaDeZona() { return g_esc.activa||g_b2_motor.activo; }
bool dbz3::escenarios::TransicionB2Activa() { return g_b2_motor.activo; }

// SLOTS_ESC-09: la pista del alta cargada suena en el combate (estado 4) si la cvar esta encendida, la declara y
// el jugador no ha elegido otra musica de combate ("original"). Se arranca una sola vez por combate y se corta al
// salir de la pelea. La vista previa del selector usa la misma entrada (`MusicaDeRegistro`).
void TickMusicaAlta(uint8_t* base) {
  static int sonando = -1;   // entrada de adx_usa.afs que estamos reproduciendo (-1 = ninguna)
  const int entrada = dbz3::escenarios::g_activa >= dbz3::escenarios::kSerie ? MusicaDeRegistro(dbz3::escenarios::g_activa) : -1;
  const bool manda = REXCVAR_GET(dbz3_escenario_musica_combate) && entrada >= 0 &&
                     rex::cvar::GetFlagByName("dbz3_musica_combate") == "original";
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  const bool en_combate = mgr && REX_LOAD_U32(mgr + 35128) == 4;
  if (manda && en_combate) {
    if (sonando == entrada) return;
    if (sonando >= 0) dbz3::pasarela::CallarMusicaPs2();
    sonando = entrada;
    const float vol = dbz3::settings::AudioMute() ? 0.0f : float(dbz3::settings::MasterVolume()) * 0.6f;
    REXLOG_INFO("dbz3 escenarios: musica del alta en el combate: adx_usa {} ('{}')", entrada,
                dbz3::escenarios::Nombre(dbz3::escenarios::g_activa, 1));
    dbz3::pasarela::OirMusicaPs2(dbz3::HostDataRoot(), "adx_usa.afs", entrada, vol);
    return;
  }
  if (sonando >= 0) {   // se acabo el combate, se apago la cvar o el jugador eligio otra musica
    dbz3::pasarela::CallarMusicaPs2();
    sonando = -1;
    REXLOG_INFO("dbz3 escenarios: musica del alta en el combate: cortada");
  }
}

void dbz3::escenarios::ComprobarZonaB(PPCContext& ctx, uint8_t* base) {
  TickMusicaAlta(base);   // SLOTS_ESC-09: pista del alta en el combate (cvar apagada de serie)
  PasoCapas(ctx, base);
  if (B2PasoMotor(ctx, base)) return;
  TickEscena(ctx, base);
  if (!REXCVAR_GET(dbz3_escenarios_zonas_b)) return;
  const uint32_t mgr = REX_LOAD_U32(dbz3::escenarios::kMgrPtr);
  // Una revancha puede reutilizar la escena sin otra llamada a sub_820C26E0.
  static const bool sonda_sel = std::getenv("DBZ3_SONDA_ESCENARIO") != nullptr;
  if (sonda_sel && mgr) {
    static uint32_t anterior = 0;
    const auto estado = REX_LOAD_U32(mgr + kEstadoCombate);
    if (estado == 4 && anterior != 4 && g_elegido_local)
      REXLOG_INFO("SE30 en pelea registro={} entrada={}", g_activa >= kSerie ? g_activa : int(REX_LOAD_U32(kG)),
                  g_activa >= kSerie ? REX_LOAD_U32(kRecs + kAnfitrion*kRec + 0x10) : 0u);
    anterior = estado;
  }
  // Sonda de nieve: probar el alta/dibujo B por el recambio real del motor,
  // sin depender de que un golpe reproduzca la escena de la avalancha.
  static const bool prueba_b = [] {
    const char* d12 = std::getenv("DBZ3_TEST_NIEVE_D12");
    const char* b = std::getenv("DBZ3_TEST_NIEVE_D12_ZONA_B");
    return d12 && std::strcmp(d12, "1") == 0 && b && std::strcmp(b, "1") == 0;
  }();
  static bool probado_b = false;
  if (prueba_b && !probado_b && mgr && REX_LOAD_U32(mgr + kEstadoCombate) == 4 &&
      !g_esc.activa && g_nieve_d12_dibujada && NieveD12Montada(base) && REX_LOAD_U32(kG + 64) == 0) {
    const uint32_t zdd = REX_LOAD_U32(kG + 32);
    probado_b = true;
    if (zdd && REX_LOAD_U32(zdd + 4) == 2) {
      CambiarZonaMotor(ctx, base);
      if (REX_LOAD_U32(kG + 64) == 1)
        REXLOG_INFO("dbz3 B2 SNOW: prueba: cambio de zona del motor (alta {}, zona B = objeto 1)", g_activa);
    }
  }
  if (!mgr || !REX_LOAD_U8(mgr + dbz3::escenarios::kAvisoRing)) return;
  // DS131: el piloto automatico de las pruebas gana el combate con el aviso de ring out (DBZ3_TEST_RINGOUT,
  // tagteam.cpp). En las arenas de B2 con zona B ese aviso es el mismo que dispara el cambio de zona: si se consume
  // (PasarZonaB) el combate sigue y el lado del jugador, que no tiene mando, acaba KO. Con la prueba activa se deja
  // el aviso al motor para que cierre el combate por ring out (como antes de existir el cambio de zona). Solo cambia
  // el comportamiento con la variable de pruebas puesta; el juego normal hace el cambio de zona de B2.
  // V2_KIT: con DBZ3_TEST_ZONAB tambien puesto, el aviso SI se consume y se pasa a la zona B (segunda zona del Kit).
  if (std::getenv("DBZ3_TEST_RINGOUT") && !std::getenv("DBZ3_TEST_ZONAB")) return;
  // Contrato: solo se cambia con el alta de la zona A cargada (`g_activa`), su `zona_b` existente y el
  // combate en estado 4 (pelea). Sin esto el aviso de ring out sigue su curso normal y acaba el combate.
  if (REX_LOAD_U32(mgr + dbz3::escenarios::kEstadoCombate) == 4 && dbz3::escenarios::PasarZonaB(ctx, base)) {
    REX_STORE_U8(mgr + dbz3::escenarios::kAvisoRing, 0);   // el aviso se consume: el combate sigue
    return;
  }
  static std::atomic<int> avisos{0};
  if (avisos.fetch_add(1) < 4)
    REXLOG_INFO("dbz3 escenarios: zona B no aplicada (alta {}, estado {}, zona_b {}; el ring out sigue normal)",
                dbz3::escenarios::g_activa, REX_LOAD_U32(mgr + dbz3::escenarios::kEstadoCombate),
                dbz3::escenarios::ZonaBDe(dbz3::escenarios::g_activa));
}
