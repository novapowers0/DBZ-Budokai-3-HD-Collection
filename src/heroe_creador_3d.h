// dbz3 - H2-08: fondos en 3D del creador y de las pantallas del Heroe.
// El creador y la sala se configuran por separado en heroe_ui.cpp.
// Mientras se dibuja Crear/Editar con el interruptor encendido se pide un combate nativo de fondo
// (hub::RequestBattleEx, modo 5) con dos luchadores ocultos (Goku 0 y Vegeta 7), HUD oculto, muneco y camara
// fija de cinematica: el mismo mecanismo que tactics/entrada.cpp:842-932. El escenario se elige por su entrada
// de data_cmn (54 = KAI_WORLD por defecto; 56 = ISLAND con DBZ3_HEROE_CREADOR_MAPA=56) buscando su registro
// en la tabla nativa 0x82323760 (mismo metodo que pasarela::EscenarioPorMapa, pasarela.cpp:392-398).
// La escena 3D del guest queda DETRAS del creador ImGui; el heroe sigue siendo la vista previa propia
// (FiguraV2 -> Pintar3D), que es la unica que refleja piezas y colores al momento. El luchador del guest no
// puede cambiar con cada pieza: el traje de combate se monta con vista_heroe.py --combate (heroe_ui.cpp:3381).
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "generated/dbz3_init.h"
#include "cinematica.h"
#include "combate.h"
#include "eu_map.h"

namespace dbz3::hub {
bool RequestBattleEx(int id1, int id2, int stage, bool p2_com, int time_s, int hp1, int hp2, int form1, int form2);
void BattleModeNext(int mode);
bool OwnBattle();
bool PedirFondoSala(int escenario);
}  // namespace dbz3::hub

namespace dbz3::heroe_creador_3d {

inline std::atomic<bool> g_visible{false};     // escena nativa a la vista (modos.cpp no pinta su fondo)
inline std::atomic<bool> g_cancelar{false};    // Salir(): el vigilante manda ring out y limpia
inline std::atomic<bool> g_trabajando{false};  // peticion + vigilancia en curso
inline std::atomic<int64_t> g_ultimo_pedido_ms{0};
inline std::atomic<bool> g_cam_ok{false};      // ya se obtuvo una camara valida de la escena

constexpr dbz3::GA kMgrPtr = 0x823D6CF4;   // mgr del combate (tactics/entrada.cpp:162)
constexpr dbz3::GA kStages = 0x82323760;   // tabla de escenarios 17 x 92 B, +0x10 mapa (pasarela.cpp:109)
constexpr uint32_t kX0 = 2096, kXPaso = 8240, kEstado = 35128, kAvisoFuera = 35569;
// Camara a la altura de la cara, con horizonte y cielo: plano general de lado de pasarela.cpp:1621-1623
// (ojo y=10, z=50; objetivo y=5, z=0, en el marco de los luchadores). Antes era la de Tactics (139/146/29), muy alta.
constexpr float kCamAlto = 10.0f, kCamAtras = 50.0f, kCamObjY = 5.0f, kCamObjZ = 0.0f;

inline int64_t AhoraMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline int64_t EnvEntero(const char* nombre, int64_t def) {
  const char* v = std::getenv(nombre);
  return v && *v ? std::atoll(v) : def;
}
inline float EnvFloat(const char* nombre, float def) {
  const char* v = std::getenv(nombre);
  return v && *v ? float(std::atof(v)) : def;
}

// Registro de escenarios (0..16) cuyo mapa en data_cmn es `mapa` (mismo metodo que pasarela.cpp:392-398).
inline int RegistroDeMapa(int mapa) {
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  for (uint32_t i = 0; base && i < 17; ++i)
    if (REX_LOAD_U32(kStages + 92u * i + 0x10) == uint32_t(mapa)) return int(i);
  return -1;
}

inline void PonerCamara() {
  dbz3::cinematica::Paso p;
  p.segundos = 1.0e6f;
  p.rel = p.fov_acerca = p.estilo_b1 = p.sin_ayuda = true;
  p.cam_ojo = {{0, 0, EnvFloat("DBZ3_HEROE_CREADOR_CAM_ALTO", kCamAlto), EnvFloat("DBZ3_HEROE_CREADOR_CAM_ATRAS", kCamAtras)}};
  p.cam_obj = {{0, 0, EnvFloat("DBZ3_HEROE_CREADOR_CAM_OBJY", kCamObjY), EnvFloat("DBZ3_HEROE_CREADOR_CAM_OBJZ", kCamObjZ)}};
  p.cam_fov = {{0, 0.785f}};
  dbz3::cinematica::Escena e;
  e.pasos.push_back(std::move(p));
  dbz3::cinematica::Empezar(std::move(e));
}

inline void OcultarActores(uint8_t* base, uint32_t mgr) {
  for (uint32_t k = 0; k < 2; ++k) {
    REX_STORE_U8(mgr + kX0 + kXPaso * k + 3261, 1);
    REX_STORE_U8(mgr + kX0 + kXPaso * k + 4925, 1);
  }
}

// Sala y Técnicas emplean la cámara del creador. El HUB posee el pedido hasta
// que lo cancela en el menú o termina su combate. El juego ejecuta el cierre.
inline std::atomic<bool> g_sala_ocupada{false};
inline std::atomic<bool> g_sala_cerrar{false};
inline std::atomic<bool> g_sala_visible{false};
inline int64_t g_sala_pedido_ms = 0;   // hilo de la interfaz
inline int g_sala_mapa = -1;          // hilo de la interfaz

inline bool SalaOcupada() { return g_sala_ocupada.load(); }
inline bool SalaVisible() {
  if (!g_sala_visible.load() || g_sala_cerrar.load() || !dbz3::hub::OwnBattle()) return false;
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
  return mgr && REX_LOAD_U32(mgr + kEstado) == 4;
}
inline void SalirSala() { if (SalaOcupada()) g_sala_cerrar = true; }

inline void PrepararSala(int mapa) {
  if (mapa < 0 || std::getenv("DBZ3_SIN_CINE") || (SalaOcupada() && mapa != g_sala_mapa)) {
    SalirSala();
    return;
  }
  if (SalaOcupada() || g_trabajando.load() || dbz3::cinematica::Activa()) return;
  const int64_t ahora = AhoraMs();
  if (ahora - g_sala_pedido_ms < 1000) return;
  g_sala_pedido_ms = ahora;
  const int reg = RegistroDeMapa(mapa);
  if (reg >= 0 && dbz3::hub::PedirFondoSala(reg)) {
    g_sala_mapa = mapa;
    REXLOG_INFO("dbz3 heroe: sala 3D: escenario {} (registro {}) pedido", mapa, reg);
  }
}

inline void IniciarSala() {
  dbz3::combate::SetMuneco(1);
  dbz3::combate::OcultarHud(true);
  PonerCamara();
}

// Se llama desde la comprobación nativa del ring out, antes de que lo consuma.
inline void CuadroSala(uint8_t* base, uint32_t mgr) {
  if (!mgr || REX_LOAD_U32(mgr + kEstado) != 4) return;
  OcultarActores(base, mgr);
  if (g_sala_cerrar.load()) {
    g_sala_visible = false;
    REX_STORE_U8(mgr + kAvisoFuera, 1);
    dbz3::cinematica::PedirResultadoRapido();
    return;
  }
  if (!dbz3::cinematica::Activa()) PonerCamara();
  const bool visible = dbz3::cinematica::CamaraEscena(nullptr, nullptr, nullptr);
  if (!g_sala_visible.exchange(visible) && visible) REXLOG_INFO("dbz3 heroe: sala 3D: visible");
}

inline void LimpiarSala(bool lanzada) {
  g_sala_visible = false;
  if (lanzada) {
    dbz3::cinematica::QuitarResultadoRapido();
    dbz3::cinematica::Cancelar();
    dbz3::combate::SetMuneco(-1);
    dbz3::combate::OcultarHud(false);
    REXLOG_INFO("dbz3 heroe: sala 3D: cerrada y limpia");
  }
  g_sala_ocupada = false;
}

// Hilo vigilante por peticion: espera a que el combate de fondo exista (hub::OwnBattle), manda el ring out si
// Salir() lo pidio (tambien mientras carga) y al acabar limpia HUD, muneco y cinematica. Una peticion por hilo.
inline void Vigilar() {
  const int64_t t0 = AhoraMs();
  bool visto = false, avisado = false;
  for (;;) {
    const bool propio = dbz3::hub::OwnBattle();
    if (propio) {
      visto = true;
      uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
      const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
      if (base && mgr) {
        const uint32_t estado = REX_LOAD_U32(mgr + kEstado);
        if (estado >= 2) OcultarActores(base, mgr);
        if (g_cancelar.load() && !avisado) {
          REX_STORE_U8(mgr + kAvisoFuera, 1);   // aviso de ring out: acaba el combate de fondo
          dbz3::cinematica::PedirResultadoRapido();
          avisado = true;
          REXLOG_INFO("dbz3 heroe: creador 3D: saliendo (ring out del combate de fondo)");
        }
      }
    } else if (visto) {
      break;   // el conector ya solto el combate
    }
    if (!visto && AhoraMs() - t0 > 15000) {   // nunca llego a existir: peticion rechazada o menu ocupado
      REXLOG_WARN("dbz3 heroe: creador 3D: el combate de fondo no llego a empezar; se limpia");
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }
  dbz3::combate::SetMuneco(-1);
  dbz3::combate::OcultarHud(false);
  dbz3::cinematica::Cancelar();
  g_visible = false;
  g_cam_ok = false;
  g_cancelar = false;
  g_trabajando = false;
  REXLOG_INFO("dbz3 heroe: creador 3D: escena nativa cerrada y limpia");
}

inline bool Pedir() {
  const int mapa = int(EnvEntero("DBZ3_HEROE_CREADOR_MAPA", 54));
  int reg = RegistroDeMapa(mapa);
  if (reg < 0) {
    REXLOG_WARN("dbz3 heroe: creador 3D: mapa {} no esta en la tabla de escenarios; se usa el registro 0", mapa);
    reg = 0;
  }
  dbz3::hub::BattleModeNext(5);   // directo al READY: ahorra la presentacion (hub.cpp:141)
  if (!dbz3::hub::RequestBattleEx(0, 7, reg, true, -1, 0, 0, 0, 0)) return false;   // Goku y Vegeta, ocultos
  dbz3::combate::SetMuneco(1);
  dbz3::combate::OcultarHud(true);
  PonerCamara();
  g_cam_ok = false;
  g_cancelar = false;
  g_trabajando = true;
  REXLOG_INFO("dbz3 heroe: creador 3D: combate de fondo pedido (mapa {} registro {})", mapa, reg);
  std::thread([] { Vigilar(); }).detach();
  return true;
}

inline void Salir() {
  if (!g_trabajando.load() && !g_visible.load()) return;
  g_visible = false;
  if (!g_cancelar.exchange(true)) REXLOG_INFO("dbz3 heroe: creador 3D: se pide cerrar la escena nativa");
}

// Llamar una vez por cuadro al principio de Crear (heroe_ui.cpp). Devuelve true si la escena nativa esta
// visible: el creador (y modos.cpp) no deben pintar su fondo 2D encima.
inline bool Paso() {
  if (!(rex::cvar::GetFlagByName("dbz3_heroe_creador_3d") == "true")) {
    if (g_trabajando.load() || g_cancelar.load() || g_visible.load()) Salir();
    return false;
  }
  if (g_trabajando.load()) {
    if (g_cancelar.load()) return false;   // terminando: fondo 2D mientras el guest vuelve al menu
    uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
    const uint32_t mgr = base ? REX_LOAD_U32(kMgrPtr) : 0;
    if (!mgr || !dbz3::hub::OwnBattle()) {
      g_visible = false;
      return false;
    }
    const uint32_t estado = REX_LOAD_U32(mgr + kEstado);
    if (estado >= 2) OcultarActores(base, mgr);
    if (estado != 4) {
      g_visible = false;
      return false;
    }
    if (!dbz3::cinematica::Activa()) PonerCamara();   // START u otro la cancela: se vuelve a poner
    float ojo[3], obj[3], giro = 0.0f;
    if (dbz3::cinematica::CamaraEscena(ojo, obj, &giro)) g_cam_ok = true;
    if (!g_cam_ok.load()) {   // aun sin camara de escena: fondo 2D un momento mas
      g_visible = false;
      return false;
    }
    g_visible = true;
    return true;
  }
  g_visible = false;
  const int64_t ahora = AhoraMs();
  if (ahora - g_ultimo_pedido_ms.load() < 250) return false;   // no martillear si el hub esta ocupado
  if (SalaOcupada() || !Pedir()) g_ultimo_pedido_ms = ahora;
  return false;
}

inline bool TapaFondo() { return g_visible.load(); }
// H2-08: mientras el combate de fondo esta pedido o a la vista, modos.cpp mantiene el panel rpg dibujado
// aunque el guest no este en el menu principal (si no, que=kNinguna, Crear() deja de llamarse y no llegan teclas).
inline bool MantienePanel() { return g_trabajando.load() || g_visible.load(); }

}  // namespace dbz3::heroe_creador_3d
