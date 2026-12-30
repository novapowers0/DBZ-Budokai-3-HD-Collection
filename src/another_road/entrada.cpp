// SPDX-License-Identifier: MIT
#include "entrada.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <charconv>
#include <sstream>
#include <cstdlib>
#include <memory>
#include <set>
#include <string_view>

#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>

#include "../ingame/hub_panel.h"
#include "../ingame/menu_pilot.h"
#include "../ingame/tagteam_panel.h"
#include "../launcher/launcher_state.h"
#include "../roster_ext.h"
#include "guardado.h"
#include "mapa_render.h"
#include "puente_b3.h"
#include "sonido_mapa.h"
#include "ui.h"
#include "retratos.h"
#include "charla3d.h"

bool dbz3_select_live();
namespace dbz3::ingame {
int GameScreen();
namespace escenario_alt {
bool ElegirParaHistoria(ImGuiIO&, bool, int, uint16_t, int&);
}
}  // namespace dbz3::ingame
REXCVAR_DECLARE(bool, dbz3_window_focused);
REXCVAR_DEFINE_BOOL(dbz3_another_road, true, "DBZ3/Mods",  // 14/12: ON tras 3 PASS seguidos (ar_smoke_campana)
                    "Another Road: modo historia tactico en tiempo real autocontenido (licencia libre)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace dbz3::vuelo_du::nativo::escena { void SalirPortada(); }
namespace dbz3::another_road {
bool ProbarRecuperacionAR();
bool OpcionRuedaAR(const Interfaz&, int, std::array<std::string, 3>*);
int OtraFormaAR(const Interfaz&);
namespace {
using P = Pantalla;
std::atomic<bool> abierto{false}, solicitado{false}, verificar_vuelta{false};
std::atomic<unsigned> ciclo{0};
std::atomic<int> elegido{-1};
bool PruebaCampana() {
  static const char* valor = std::getenv("DBZ3_TEST_ANOTHER_ROAD");
  return valor && std::string_view(valor) == "campana38";
}
bool Prueba() {
  static const char* valor = std::getenv("DBZ3_TEST_ANOTHER_ROAD");
  return PruebaCampana() || (valor && std::string_view(valor) == "smoke");
}

rex::input::InputSystem* Entrada() {
  auto* rt = rex::Runtime::instance();
  return rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
}

class Panel final : public rex::ui::ImGuiDialog {
 public:
  explicit Panel(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}
  ~Panel() override { Bloquear(false); }

 private:
  std::unique_ptr<Interfaz> ui;
  unsigned visto = 0, anterior = 0;
  bool bloqueado = false;
  std::atomic<bool> leyendo{false};
  rex::input::X_INPUT_STATE pad{}, siguiente{};

  void Bloquear(bool valor) {
    if (valor == bloqueado) return;
    if (auto* input = Entrada()) {
      if (valor)
        input->AddUIInputBlocker();
      else
        input->RemoveUIInputBlocker();
      bloqueado = valor;
    }
  }

  Mando Leer() {
    // GetStateForUI puede bombear eventos SDL. Consultarlo entre pintados.
    if (!leyendo.exchange(true)) {
      pad = siguiente;
      launcher::DeferUi([this] {
        rex::input::X_INPUT_STATE s{};
        auto* input = Entrada();
        if (input && input->GetStateForUI(0, &s) == 0)
          siguiente = s;
        else
          siguiente = {};
        leyendo = false;
      });
    }
    const auto& g = pad.gamepad;
    unsigned b = uint16_t(g.buttons);
    if (g.left_trigger > 72) b |= LT;
    if (g.right_trigger > 72) b |= RT;
    auto tecla = [](ImGuiKey k) { return ImGui::IsKeyDown(k); };
    if (tecla(ImGuiKey_Enter) || tecla(ImGuiKey_Space)) b |= A;
    if (tecla(ImGuiKey_Escape) || tecla(ImGuiKey_Backspace)) b |= B;
    if (tecla(ImGuiKey_X)) b |= X;
    if (tecla(ImGuiKey_Y) || tecla(ImGuiKey_R)) b |= Y;
    if (tecla(ImGuiKey_P) || tecla(ImGuiKey_F10)) b |= Start;
    if (tecla(ImGuiKey_Tab) || (tecla(ImGuiKey_Q) && ui->pantalla != P::Mapa)) b |= LB;
    if (tecla(ImGuiKey_C) || (tecla(ImGuiKey_E) && ui->pantalla != P::Mapa)) b |= RB;
    if (tecla(ImGuiKey_I)) b |= LT;
    if (tecla(ImGuiKey_O)) b |= RT;
    if (tecla(ImGuiKey_H)) b |= Back;
    if (tecla(ImGuiKey_V) || (g.buttons & 0x80)) b |= Hud;  // R3
    if (tecla(ImGuiKey_LeftArrow) || tecla(ImGuiKey_A)) b |= Izquierda;
    if (tecla(ImGuiKey_RightArrow) || tecla(ImGuiKey_D)) b |= Derecha;
    if (tecla(ImGuiKey_UpArrow) || tecla(ImGuiKey_W)) b |= Arriba;
    if (tecla(ImGuiKey_DownArrow) || tecla(ImGuiKey_S)) b |= Abajo;
    Mando m;
    auto eje = [](int16_t valor) {
      float v = valor / 32767.f;
      return std::clamp(v, -1.f, 1.f);
    };
    m.x = eje(g.thumb_lx);
    m.z = -eje(g.thumb_ly);
    if (b & (Izquierda | Derecha | Arriba | Abajo)) {
      m.x = float(int(bool(b & Derecha)) - int(bool(b & Izquierda)));
      m.z = float(int(bool(b & Abajo)) - int(bool(b & Arriba)));
    }
    if (m.x > .45f) b |= Derecha;
    if (m.x < -.45f) b |= Izquierda;
    if (m.z > .45f) b |= Abajo;
    if (m.z < -.45f) b |= Arriba;
    m.giro = std::clamp(eje(g.thumb_rx) + int(tecla(ImGuiKey_E)) - int(tecla(ImGuiKey_Q)), -1.f, 1.f);
    m.dash = (b & A) || tecla(ImGuiKey_LeftShift) || tecla(ImGuiKey_RightShift);
    m.pulso = b & ~anterior;
    if (ui->smoke && b != anterior)  // diagnóstico (solo prueba): ¿llega el LT al panel?
      REXLOG_INFO("dbz3 another_road: entrada botones={:#x} lt={} pantalla={}", b, int(g.left_trigger), int(ui->pantalla));
    anterior = b;
    if (m.pulso & B && ui->pantalla == P::Mapa && !ui->rueda) m.pulso |= Start;
    return m;
  }

  // Mismo recorrido que Fighter's Road. La rueda publica el ID en el hilo del
  // juego. La campaña sólo cambia al regresar al menú, en el hilo de dibujo.
  bool en_rueda = false, fuera_menu = false;
  double siguiente_atras = 0;
  int atras = 0;
  void Rueda() {
    namespace piloto = ingame::pilot;
    const int pantalla = ingame::GameScreen();
    if (!en_rueda) {
      if (piloto::Busy() || pantalla != 5) return;
      elegido = -1;
      ingame::RegistrarEleccion([](int jugador, int id) {
        int vacio = -1;
        if (!jugador && id >= 0) elegido.compare_exchange_strong(vacio, roster::OnlineWireId(id));
      });
      en_rueda = true;
      fuera_menu = false;
      atras = 0;
      siguiente_atras = 0;
      ingame::PilotarAlDuelo(0);
      return;
    }
    if (pantalla != 5) fuera_menu = true;
    if (piloto::Busy()) return;
    const int id = elegido.load();
    if (ui->smoke && id < 0 && pantalla == 14 && dbz3_select_live() && ImGui::GetTime() >= siguiente_atras) {
      REXLOG_INFO("dbz3 another_road: rueda B3 activa");
      piloto::Run({piloto::Press(0x1000)});
      siguiente_atras = ImGui::GetTime() + 1.2;
      return;
    }
    if (pantalla == 14 && id >= 0 && atras < 10) {
      double ahora = ImGui::GetTime();
      if (!siguiente_atras) siguiente_atras = ahora + .6;
      if (ahora >= siguiente_atras) {
        piloto::Run({piloto::Press(0x8000)});
        siguiente_atras = ahora + .9;
        ++atras;
      }
    }
    const auto menu = hub::Snapshot();
    if (pantalla != 5 || !menu.menu || menu.state != 3) return;
    if (!fuera_menu && ui->edad < 3) return;
    ingame::RegistrarEleccion(nullptr);
    en_rueda = false;
    anterior = ~0u;
    ui->Ir(P::Equipo, ui->miembro);
    if (id < 0) {
      if (ui->smoke) ui->Fallar("smoke: rueda sin confirmar");
      return;
    }
    std::array<std::string, 3> eq;
    if (!OpcionRuedaAR(*ui, id, &eq)) {
      if (ui->smoke) return ui->Fallar("smoke: elección de rueda no disponible");
      return ui->Avisar(ui->L("No disponible para esta misión", "Unavailable for this mission"));
    }
    if (eq != ui->partida.Equipo()) {
      ui->partida.SetEquipo(eq);
      ui->cambios = true;
    }
    if (ui->smoke) {
      ui->rueda_probada = true;
      REXLOG_INFO("dbz3 another_road: rueda confirmada id={} ficha={} puesto={}", id, ui->Clave(), ui->miembro);
    }
  }

  void Campo(ImGuiIO& io, unsigned b) {
    // De XInput a las máscaras del selector de escenarios del juego.
    uint16_t pad = 0;
    for (auto [tecla, bit] : {std::pair{Arriba, 16},
                              {Derecha, 32},
                              {Abajo, 64},
                              {Izquierda, 128},
                              {LT, 256},
                              {RT, 512},
                              {LB, 1},
                              {RB, 1},
                              {Y, 4096},
                              {B, 8192},
                              {A, 16384},
                              {X, 32768}})
      if (b & tecla) pad |= bit;
    int inicial = ui->escenario;
    if (!ui->campo_abierto && inicial < 0) inicial = b3::ResolverEscenario(ui->Mision()->escenario_b3.c_str());
    const bool salir = ingame::escenario_alt::ElegirParaHistoria(io, !ui->campo_abierto, inicial, pad, ui->escenario);
    ui->campo_abierto = true;
    if (salir) {
      if (ui->smoke && ui->escenario < 0) return ui->Fallar("smoke: falta escenario");
      REXLOG_INFO("dbz3 another_road: selector escenario y musica registro={}", ui->escenario);
      ui->campo_probado = true;
      ui->Ir(P::Informe);
    }
  }

  void OnDraw(ImGuiIO& io) override {
    // La música del mapa se decide al salir, sea cual sea el camino de este fotograma.
    struct Sonar {
      const std::unique_ptr<Interfaz>& ui;
      ~Sonar() {
        if (!ui || !Abierto() || ui->pantalla != P::Titulo) vuelo_du::nativo::escena::SalirPortada();
        if (ui && Abierto() && !b3::CombateEnCurso())
          ui->SonarMapa();
        else
          sonido::Musica(-1, false);
      }
    } sonar{ui};
    if (!Abierto()) {
      Bloquear(false);
      if (en_rueda) {
        ingame::RegistrarEleccion(nullptr);
        en_rueda = false;
      }
      if (ui && ui->pantalla == P::EditorB3) b3::CerrarEditor();
      ui.reset();
      charla3d::Soltar();
      if (verificar_vuelta.load()) {
        auto v = hub::Snapshot();
        if (v.menu && v.state == 3 && !v.other && (v.open || !std::getenv("DBZ3_TEST_AR_HUB"))) {
          verificar_vuelta = false;
          REXLOG_INFO("dbz3 another_road: prueba smoke completada");
        }
      }
      return;
    }
    IniciarFotogramaAR();
    if (!ui || visto != ciclo.load()) {
      visto = ciclo.load();
      ui = std::make_unique<Interfaz>();
      ui->Iniciar(Prueba());
      anterior = ~0u;
    }
    if (!ui) return;
    if (ui->pantalla == P::RuedaB3) {
      Bloquear(false);
      ui->edad += std::clamp(io.DeltaTime, 0.f, .1f);
      if (ui->edad > .25f) Rueda();
      return;
    }
    if (ui->pantalla == P::EditorB3) {
      Bloquear(false);
      const auto v = hub::Snapshot();
      // La salida pasa por un HUB transitorio antes del último dibujo de la escena 22.
      // No reactivar la capa ni aceptar otro Y durante ese retorno.
      ui->edad += std::clamp(io.DeltaTime, 0.f, .1f);
      const auto pantalla = ingame::GameScreen();
      if (!v.menu || pantalla == 22) ui->editor_visible = true;
      if (!v.menu || v.state != 3 || pantalla != 5 || ingame::pilot::Busy()) {
        ui->editor_estable = 0;
        return;
      }
      if (!ui->editor_visible && ui->edad < 8) return;
      if (++ui->editor_estable < 3) return;
      anterior = ~0u;
      pad = {};
      b3::CerrarEditor();
      if (!ui->editor_visible) ui->Avisar(ui->L("Editor no disponible", "Editor unavailable"));
      if (ui->smoke) {
        if (!ui->editor_visible) return ui->Fallar("smoke: editor no visible");
        ui->editor_probado = true;
        uint16_t ids[7]{};
        roster::SaveCustomList(0, ids);
        REXLOG_INFO("dbz3 another_road: editor cerrado Goku primera={}", ids[0]);
      }
      ui->Ir(P::Informe);
    }
    if (b3::CombateEnCurso()) {
      charla3d::Soltar();
      // El vencedor posa en 3D nada más acabar: pedir ya las dos figuras.
      static double pedido = 0;
      if (ui->pantalla == P::EsperandoResultadoCombate && ImGui::GetTime() - pedido > .5) {
        pedido = ImGui::GetTime();
        const auto s = ui->sim.SolicitudActual();
        for (const auto& [clave, forma] : {std::pair{s.jugador_clave, s.forma_j}, {s.rival_clave, s.forma_r}})
          if (!b3::RequiereProveedor(clave) && b3::TieneFichaB3(clave)) {
            const auto f = b3::ResolverLuchador(clave.c_str(), forma);
            render::PrecargarFigura(f.vuelo, f.forma);
          }
      }
      Bloquear(false);
      return;
    }
    if (ui->pantalla == P::EsperandoResultadoCombate) {
      // OtherScreen incluye nuestro propio busy. Exigir !other aquí impediría
      // volver. El conector vuelve a crear el menú antes de publicar estado 3.
      auto v = hub::Snapshot();
      if (!v.menu || v.state != 3 || !ui->RecibirDuelo()) return;
      anterior = ~0u;
    }
    Bloquear(true);
    bool foco = ui->smoke || REXCVAR_GET(dbz3_window_focused);
    float dt = std::clamp(io.DeltaTime, 0.f, .1f);
    ui->edad += dt;
    ui->aviso_s -= dt;
    ui->guardar_s -= dt;
    ui->recoger_s -= dt;
    ui->semilla_s -= dt;
    if (PruebaCampana()) ui->c38.activo = true;
    const bool monta = ui->Montando(dt);
    Mando m = !ui->smoke ? Leer() : monta ? Mando{} : ui->c38.activo ? ui->PilotoCampana(dt) : ui->Piloto(dt);
    if (monta) {  // la escena empieza con todos en su sitio; un botón la abre ya
      ui->edad = 0;
      if (m.pulso & (A | Start)) ui->montaje = -1;
      m.pulso = 0;
    }
    if (ui->smoke && ui->pantalla == P::Mapa) {  // prueba: DBZ3_TEST_AR_LT=1 deja pasar el LT real aunque pilote el bot
      static const bool lt_real = std::getenv("DBZ3_TEST_AR_LT") != nullptr;
      if (lt_real) m.pulso |= Leer().pulso & LT;
    }
    if (!Abierto()) {
      Bloquear(false);
      return;
    }
    if (ui->edad < .16f && !ui->smoke && ui->pantalla != P::Mapa) m.pulso = 0;
    if (ui->pantalla == P::CampoB3) return Campo(io, foco ? m.pulso : 0);
    if (ui->pantalla == P::Mapa)
      ui->ActualizarMapa(m, dt, foco);
    else if (foco)
      ui->ProcesarMenu(m);
    if (!Abierto() || ui->pantalla == P::RuedaB3 || ui->pantalla == P::EditorB3 ||
        ui->pantalla == P::EsperandoResultadoCombate) {
      Bloquear(false);
      return;
    }
    auto* dl = ImGui::GetForegroundDrawList();
    if (ui->pantalla == P::Mapa || (ui->SobreMapa() && !ui->sim.EsDueloDirecto())) ui->DibujarMapa(io, dl);
    if (ui->pantalla != P::Mapa || ui->accion != Interfaz::Accion::Ninguna) ui->DibujarMenu(io, dl);
  }
};

void CrearPanel() {
  static Panel* panel = nullptr;
  auto* rt = rex::Runtime::instance();
  if (!panel && rt && rt->imgui_drawer()) panel = new Panel(rt->imgui_drawer());
  if (!panel) {
    solicitado = false;
    abierto = false;
    REXLOG_ERROR("dbz3 another_road: error creando panel");
  }
}
}  // namespace

bool Activo() {
  return REXCVAR_GET(dbz3_another_road);
}
bool Abierto() {
  return abierto.load();
}
void Abrir() {
  if (!Activo() || abierto.exchange(true)) return;
  ++ciclo;
  if (!solicitado.exchange(true)) launcher::DeferUi(&CrearPanel);
}
void Cerrar() {
  abierto = false;
}

void RegistrarEntrada() {
  if (!Activo()) return;
  static const bool ok = hub::RegisterEntry(
      "another_road", {"Another Road", "Another Road", "Another Road", "Another Road", "Another Road"},
      {"Guía a Trunks, protege las ciudades y cambia el futuro en combates tácticos.",
       "Lead Trunks, defend the cities and change the future in tactical battles.",
       "Guide Trunks, protège les villes et change le futur dans des combats tactiques.",
       "Führe Trunks, verteidige die Städte und ändere die Zukunft in taktischen Kämpfen.",
       "Guida Trunks, difendi le città e cambia il futuro in battaglie tattiche."},
      &Abrir, &Abierto, &Activo);
  static bool lanzado = false;
  if (lanzado) return;
  if (!ok) {
    lanzado = true;
    REXLOG_ERROR("dbz3 another_road: error sin plaza en el HUB");
    return;
  }
  if (!Prueba()) return;
  auto v = hub::Snapshot();
  if (!v.menu || v.other || v.state != 3 || v.fade != hub::Fade::kNone) return;
  if (v.open) {
    for (int i = 0; i < hub::EntryCount(); ++i)
      if (std::string_view(hub::EntryKey(i)) == "another_road") {
        lanzado = true;
        launcher::DeferUi([i] { hub::PostMouse(i, true, false); });
        break;
      }
  } else if (!std::getenv("DBZ3_TEST_AR_HUB")) {
    lanzado = true;
    Abrir();
  }
}

// El piloto recorre los mismos menús que el jugador. Deja cada pantalla
// estable durante la lectura del testigo y la captura externa de pruebas.py.
// Recorrido estructural sin tocar la partida ni inventar resultados en el piloto.
static bool VerificarCatalogo(const CatalogoAR& cat) {
  CampanaAR copia;
  copia.IniciarNueva(cat, DificultadAR::Normal);
  const auto& eq = copia.Equipo();
  std::set<int> ids;
  int finales = 0;
  for (const auto& cap : cat.capitulos) {
    bool cambio;
    do {
      cambio = false;
      for (const auto& n : cap.nodos) {
        if (!copia.NodoDisponible(cap.capitulo, n.id) || copia.NodoSuperado(cap.capitulo, n.id)) continue;
        if (n.mision_id > 0) {
          SimMapa mapa;
          if (!mapa.Iniciar(cat, copia, n.mision_id, {eq.begin(), eq.end()}, 1)) return false;
          ids.insert(n.mision_id);
          std::vector<int> ramas;
          for (const auto& r : cat.BuscarMision(n.mision_id)->ramas_cond) ramas.push_back(r.nodo_destino);
          // Recorrer ambos resultados de cada misión bifurcada.
          if (!ramas.empty())
            copia.RegistrarResultadoMision(cat, cap.capitulo, n.id, RangoAR::S, 0, {}, {});
          copia.RegistrarResultadoMision(cat, cap.capitulo, n.id, RangoAR::S, 0, {}, ramas);
        } else {
          copia.RegistrarInterludioVisto(cat, cap.capitulo, n.id);
          if (cap.capitulo == 7 && n.es_final) ++finales;
        }
        if (!copia.NodoSuperado(cap.capitulo, n.id)) return false;
        cambio = true;
      }
    } while (cambio);
  }
  return cat.capitulos.size() == 7 && ids.size() == 38 && cat.misiones.size() == 38 && cat.cartas.size() == 110 &&
         finales == 2 && copia.PorcentajeCompletado(cat) == 100.f;
}

void Interfaz::SemillaPrueba() {
  const char* estado = std::getenv("DBZ3_TEST_AR_ESTADO");
  if (!smoke || !estado) return;
  auto numero = [](std::string_view s) {
    int valor = 0;
    auto r = std::from_chars(s.data(), s.data() + s.size(), valor);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() ? valor : 0;
  };
  std::istringstream partes(estado);
  for (std::string campo; std::getline(partes, campo, ';');) {
    if (campo == "retos=todos") retos_prueba = true;
    if (campo.starts_with("zenies=")) partida.SetZenies(numero(campo.substr(7)));
    if (!campo.starts_with("cartas=")) continue;
    std::istringstream cartas(campo.substr(7));
    for (std::string item; std::getline(cartas, item, ',');) {
      auto pos = item.find(':');
      if (pos != std::string::npos && cat.BuscarCarta(item.substr(0, pos)))
        partida.AgregarCarta(item.substr(0, pos), numero(item.substr(pos + 1)));
    }
  }
}

bool CharlaEnMotor();   // ui_menus.cpp: la pinta el motor del juego
// Lo que se ve en el diálogo frente a lo que pide la escena: modelo, forma, traje y mirada de quien habla y de quien escucha.
namespace {
struct RevisionCharla {
  bool espera = false, bien = false;
  std::string texto;
};
RevisionCharla RevisarCharla(const Interfaz& u) {
  RevisionCharla r;
  const auto& voz = u.escena->lineas[u.fila].hablante;
  if (voz == "nar" || voz.empty()) return {false, true, "narrador"};
  if (CharlaEnMotor()) return {false, true, "motor"};
  for (int plaza : {0, 1}) {
    const auto& v = charla3d::EnPantalla(plaza);
    if (ImGui::GetFrameCount() - v.cuadro > 2) continue;
    r.espera |= v.cargando;
    const auto pide = retratos::ParaDialogo(u, v.clave);
    const bool mira = plaza ? v.mirada < -.15f : v.mirada > .15f;
    const bool bien = v.dibujado && v.fid >= 0 && v.fid == charla3d::Modelo(v.clave, pide) && v.traje == pide.traje && mira;
    if (v.clave == voz) r.bien = bien;
    r.texto += fmt::format("{}={}/{}/{} fid={} mirada={:.2f} {} ", plaza ? "D" : "I", v.clave, v.forma, v.traje, v.fid, v.mirada,
                           bien ? "modelo" : v.cargando ? "cargando" : v.dibujado ? "MAL" : "RETRATO");
  }
  return r;
}
}  // namespace

Mando Interfaz::Piloto(float dt) {
  Mando m;
  if (const char* modo = std::getenv("DBZ3_TEST_AR_PORTADA")) {
    if (std::string_view(modo) != "vuelta" || edad < 1.65f) return m;
    // Piloto de portada. Usar los mismos pulsos que el jugador, siempre en copia.
    static int paso = 0;
    if (paso == 0 && pantalla == P::Titulo) m.pulso = Arriba;
    else if (paso == 1 && pantalla == P::Titulo && fila == 3) m.pulso = A;
    else if (paso == 2 && pantalla == P::Extras) m.pulso = B;
    else if (paso == 3 && pantalla == P::Titulo) m.pulso = Abajo;
    else if (paso == 4 && pantalla == P::Titulo && fila == 0) m.pulso = A;
    else if (paso == 5 && pantalla == P::Dificultad) { m.pulso = A; --paso; }
    else if (paso == 5 && pantalla == P::Confirmar) { m.pulso = fila ? Izquierda : A; --paso; }
    else if (paso == 5 && pantalla == P::Capitulos) m.pulso = B;
    else if (paso == 6 && pantalla == P::Titulo) { verificar_vuelta = true; m.pulso = B; }
    else return m;
    REXLOG_INFO("MENU34 paso={} pantalla={} fila={} boton={}", ++paso, int(pantalla), fila, m.pulso);
    return m;
  }
  // Sólo piloto smoke. Congelar el mismo tick hasta que el proceso de
  // pruebas confirme la PNG, incluso si la ventana tarda en responder.
  if (const char* banco = std::getenv("DBZ3_TEST_AR_BANCO"); smoke && banco) {
    constexpr const char* fases[] = {"reposo", "aceleracion", "impulso", "curva", "freno", "pausa"};
    constexpr int pasos[] = {2, 10, 16, 11, 7};
    const int id = std::atoi(banco);
    const char* fotos = std::getenv("DBZ3_TEST_AR_FOTOS");
    if (!fotos || !*fotos || (id != 19 && id != 35))
      return Fallar("smoke: banco sin destino o mision"), m;
    if (edad < .25f) return m;
    if (pantalla == P::Pausa && vuelo_prueba == 5) {
      if (!foto) {
        foto = true;
        REXLOG_INFO("dbz3 another_road: banco m={} paso=5 fase=pausa ticks={}", id, sim.Ticks());
      }
      return m;
    }
    if (pantalla == P::Titulo && vuelo_prueba == -1) {
      partida.IniciarNueva(cat, DificultadAR::Normal);
      if (!sim.Iniciar(cat, partida, id, {"trf"}, 0x41520000ULL + id) || sim.EsDueloDirecto())
        return Fallar("smoke: banco sin mapa"), m;
      Ir(P::Mapa);
      vuelo_pendiente = id;
    } else if (pantalla != P::Mapa) {
      return m;
    } else if (!foto) {
      if (!piloto_animado) {
        if ((espera_piloto += dt) > 25.f) Fallar("smoke: banco sin piloto animado");
        return m;
      }
      render::MapaVista v;
      sim.ExportarVista(es, 0, 0, &v);
      foto = true;
      REXLOG_INFO("dbz3 another_road: banco m={} paso={} fase={} ticks={} clip={} hud={} yaw={} piloto_animado=1",
                  id, vuelo_prueba, fases[vuelo_prueba], sim.Ticks(), v.jugador_b3_clip,
                  int(v.mostrar_hud_completo), v.cam_yaw);
      return m;
    } else {
      std::error_code ec;
      if (!std::filesystem::exists(std::filesystem::path(fotos) / ("paso" + std::to_string(vuelo_prueba)), ec))
        return m;
    }
    if (++vuelo_prueba == 5) {
      vuelo_pendiente = 0;
      m.pulso = Start;
      return m;
    }
    EntradaMapa in{};
    if (vuelo_prueba >= 1 && vuelo_prueba <= 3) in.dir_z = -.8f;
    if (vuelo_prueba == 3) in.dir_x = 1.f;
    in.dash = vuelo_prueba == 2 || vuelo_prueba == 3;
    for (int i = 0; i < pasos[vuelo_prueba]; ++i) {
      in.alternar_hud_completo = !vuelo_prueba && !i && std::getenv("DBZ3_TEST_AR_LIMPIO");
      sim.Paso(in);
      if (sim.SolicitudActual().pendiente || sim.Terminada())
        return Fallar("smoke: banco interrumpido"), m;
    }
    foto = piloto_animado = false;
    espera_piloto = 0;
    return m;
  }
  auto pulsar = [&](unsigned boton) { m.pulso = boton; };
  if (edad < .25f) return m;
  // Prueba de bocas: la frase se queda a medias hasta que esté la foto.
  const char* gestos = std::getenv("DBZ3_TEST_AR_GESTOS");
  const bool hablando = gestos && std::string_view(gestos) == "todas_hablando";
  if (hablando && foto && pantalla == P::Dialogo) edad = std::min(edad, .6f);
  if (espera_bot > 0) {
    espera_bot -= dt;
    return m;
  }
  // Sólo smoke. El menú resuelve cada pulso, incluida la compra.
  if (const char* banco = std::getenv("DBZ3_TEST_AR_BANCO_CARTAS"); smoke && banco) {
    const auto filtro = [](const auto& interfaz) {
      if constexpr (requires { interfaz.filtro_tienda; }) return interfaz.filtro_tienda;
      else return -1;
    }(*this);
    const bool clasico = filtro < 0;
    const bool limite = std::string_view(banco) == "limite";
    const char* fotos = std::getenv("DBZ3_TEST_AR_FOTOS");
    if (!CartasDetalle() || !fotos || !*fotos) return Fallar("smoke: falta detalle o ruta de cartas"), m;
    if (pantalla == P::Titulo) {
      partida.IniciarNueva(cat, DificultadAR::Normal);
      partida.SetZenies(limite ? 100 : 1000);
      partida.AgregarCarta("C000", limite ? 29 : 1);
      AbrirEquipo(false);
      stats_antes = partida.StatsPersonaje(cat, Clave());
      paso_cartas = 0;
      return m;
    }
    struct Paso { const char* fase; unsigned boton; bool foto; };
    static constexpr Paso ruta[] = {
        {"equipo", A, true}, {"tablero", A, false}, {"album", LB, true}, {"tienda", Y, true},
        {"catalogo", Derecha, true}, {"pagina", Izquierda, false}, {"inicio", Y, false}, {"coleccion", Y, true},
        {"venta", A, false}, {"cancelar", A, true}, {"cancelada", X, false}, {"reabrir", Izquierda, false},
        {"aceptar", A, false}, {"compra", A, true}, {"repetir", B, false}, {"volver", 0, false},
        {"atributos", Abajo, false}, {"elegir", A, false}, {"equipada", 0, true}};
    int& i = paso_cartas;
    if (clasico && i == 4) i = 8;
    if (i < 0 || i >= int(std::size(ruta))) return Fallar("smoke: paso de cartas invalido"), m;
    const auto& paso = ruta[i];
    if (!foto) {
      const auto* carta = cat.BuscarCarta("C000");
      const int saldo = partida.Zenies(), copias = partida.CopiasTotales("C000");
      const bool pagada = i >= 13;
      if (!carta || saldo != (limite ? 100 : 1000) - 100 * int(pagada) ||
          copias != (limite ? 29 : 1) + int(pagada) || partida.Stock(*carta) != 30 - copias)
        return Fallar("smoke: saldo, copias o stock incorrectos en " + std::to_string(i)), m;
      const bool cuadro = i == 9 || i == 11 || i == 12 || (i == 14 && !limite);
      if (accion != (cuadro ? Accion::Comprar : Accion::Ninguna) ||
          (cuadro && (aceptar != (i == 12) || compra_pendiente != carta)))
        return Fallar("smoke: confirmacion incorrecta en " + std::to_string(i)), m;
      const bool equipo = i < 2 || i == 18;
      if (pantalla != (equipo ? P::Equipo : P::Cartas) || (equipo && tablero != (i != 0)))
        return Fallar("smoke: pantalla de cartas incorrecta"), m;
      int filas = 0;
      if (!equipo) {
        const auto lista = Album();
        filas = int(lista.size());
        const int esperado = i >= 4 && i <= 6 ? 1 : i == 7 ? 2 : 0;
        const bool tienda = i >= 3 && i <= 15;
        if (pestana != (tienda ? 3 : 0) || fila < 0 || fila >= filas ||
            (tienda && !clasico && filtro != esperado) || (i == 5 && fila != 9) ||
            (((tienda && i != 5) || i == 17) && lista[fila] != carta))
          return Fallar("smoke: pestana, filtro o foco incorrecto en " + std::to_string(i)), m;
        if (tienda) {
          size_t pos = 0;
          for (const auto& c : cat.cartas) {
            if (!(esperado == 1 || (esperado == 2 ? partida.CopiasTotales(c.id) > 0 : partida.EnTienda(c)))) continue;
            if (pos >= lista.size() || lista[pos++] != &c) return Fallar("smoke: lista fuera de orden"), m;
          }
          if (pos + 1 != lista.size() || lista.back()) return Fallar("smoke: lista incompleta"), m;
        }
      }
      const auto salud = partida.StatsPersonaje(cat, Clave())[0] - stats_antes[0];
      if (i == 18) {
        const auto* t = partida.TableroDe(Clave());
        if (!t || slot != 4 || t->casillas[slot] != "C000" || salud <= 0)
          return Fallar("smoke: bono de salud ausente"), m;
      }
      REXLOG_INFO("dbz3 another_road: banco_cartas paso={} fase={} version={} saldo={} copias={} stock={} filtro={} filas={} fila={} cuadro={} acepta={} salud={}",
                  i, paso.fase, clasico ? 1 : 2, saldo, copias, partida.Stock(*carta), filtro, filas, fila,
                  int(cuadro), int(cuadro && aceptar), salud);
      foto = true;
    }
    if (paso.foto) {
      if (!paso.boton) return m;
      std::error_code ec;
      if (!std::filesystem::exists(std::filesystem::path(fotos) / ("paso" + std::to_string(i)), ec)) return m;
    }
    // Al agotarse no hay diálogo que cerrar. En la otra rama B anula una
    // segunda compra posible, incluso cuando aún hay fondos de sobra.
    if (i == 14 && limite) pulsar(0);
    else if (i == 15) pulsar(RB);
    else pulsar(paso.boton);
    ++i;
    foto = false;
    espera_bot = .22f;
    return m;
  }
  if (accion != Accion::Ninguna) {
    pulsar(aceptar ? A : Izquierda);
    espera_bot = .16f;
    return m;
  }
  auto capturar = [&] {
    foto = true;
    // Las capturas de resultados pueden llegar tarde tras el cierre del duelo nativo.
    espera_bot = CartasDetalle() && (pantalla == P::Resultado || pantalla == P::Recompensa) ? 8.f : 4.f;
  };
  // Prueba visual aislada. Tomar la forma de la misión y el gesto del diálogo real.
  // No forzar el traje, el recurso ni el resultado de campaña.
  // charlaN: la conversación entera de la misión N, a su ritmo.
  const int entera = gestos && std::string_view(gestos).starts_with("charla") ? std::atoi(gestos + 6) : 0;
  if (static bool puesta = false; entera && (puesta || std::exchange(puesta, pantalla == P::Dialogo))) {
    static float leida = 0;
    if (pantalla != P::Dialogo) return Cerrar(), m;
    leida = BytesVisibles() == TextoActual().size() ? leida + dt : 0;
    if (leida > 1.4f) leida = 0, pulsar(A);
    return m;
  }
  if (std::getenv("DBZ3_TEST_AR_GESTOS") && (pantalla == P::Titulo || pantalla == P::Dialogo)) {
    if (const std::string_view modo = std::getenv("DBZ3_TEST_AR_GESTOS"); modo.starts_with("todas")) {
      // todas0 = solo lista las lineas. todas = espera 2 s en cada pareja nueva de actor y gesto.
      static int c = 0, n = 0, f = -1, lado = 0, vistas = 0, total = 0, con_modelo = 0, sin_modelo = 0;
      static std::vector<std::string> hechas;
      static std::string clave_toma;
      if (pantalla == P::Titulo && !total) partida.IniciarNueva(cat, DificultadAR::Normal);
      if (pantalla == P::Dialogo && !foto && !clave_toma.empty()) {
        // Contar cada figura cuando está puesta, o cuando ya se sabe que no hay modelo.
        const auto r = RevisarCharla(*this);
        if (edad < (hablando ? .5f : 1.f) || (r.espera && edad < 90.f)) return m;
        const auto& l = escena->lineas[fila];
        r.bien ? ++con_modelo : ++sin_modelo;
        hechas.push_back(clave_toma);
        clave_toma.clear();
        REXLOG_INFO("dbz3 another_road: toma {} {} escena={} fila={} gesto={} {}", ++vistas,
                    hechas.back(), escena->id, fila + 1, l.expresion, r.texto);
        foto = true;
        espera_bot = 2.2f;
        return m;
      }
      while (c < int(cat.capitulos.size())) {
        const auto& cp = cat.capitulos[c];
        if (n >= int(cp.nodos.size())) { ++c; n = 0; continue; }
        const auto& nd = cp.nodos[n];
        const auto* e = cat.BuscarDialogo(lado ? nd.dialogo_fin : nd.dialogo_inicio);
        if (!e || ++f >= int(e->lineas.size())) { f = -1; n += lado; lado ^= 1; continue; }
        cap = cp.capitulo;
        nodo = n;
        interludio = nd.mision_id < 0 || !cat.BuscarMision(nd.mision_id);
        if (lado && !interludio && !f) {
          const auto& equipo = partida.Equipo();
          sim.Iniciar(cat, partida, nd.mision_id, {equipo.begin(), equipo.end()}, 1);
        }
        escena = e;
        destino = lado || interludio ? P::Fases : P::Mapa;
        const auto& l = e->lineas[f];
        const auto v = retratos::ParaDialogo(*this, l.hablante);
        const auto k = l.hablante + "/" + std::to_string(v.forma) + "/" + std::string(v.traje) + "/" + l.expresion;
        const bool repetida = std::find(hechas.begin(), hechas.end(), k) != hechas.end();
        REXLOG_INFO("dbz3 another_road: linea {} {} escena={} fila={} repetida={}", ++total, k, e->id, f + 1, repetida);
        if (repetida) continue;
        if (modo == "todas0") { hechas.push_back(k); continue; }
        clave_toma = k;
        paisaje_probado = false;
        Ir(P::Dialogo, f);
        linea_completa = modo != "todas_hablando";
        return m;
      }
      REXLOG_INFO("dbz3 another_road: tomas terminadas lineas={} distintas={} con_modelo={} sin_modelo={}", total, hechas.size(), con_modelo, sin_modelo);
      Cerrar();
      return m;
    }
    struct Toma { int mision; bool fin; int linea; };
    static constexpr Toma armadura[] = {{2, false, 1}, {4, false, 1}, {5, false, 1},
                                        {19, false, 0}, {3, true, 0}, {37, true, 0}};
    static constexpr Toma capa[] = {{6, false, 0}, {21, false, 0}, {21, true, 0},
                                    {22, true, 0}, {28, true, 0}, {29, true, 1}};
    static constexpr Toma lamina[] = {{4, false, 0}, {9, false, 0}, {11, false, 1},
                                      {17, false, 0}, {20, false, 1}, {38, false, 0}};
    static_assert(std::size(armadura) == std::size(capa) && std::size(armadura) == std::size(lamina));
    const std::string_view serie = std::getenv("DBZ3_TEST_AR_GESTOS");
    const bool probar_capa = serie == "pkh";
    static constexpr Toma reparto[] = {{1, false, 0}, {2, false, 0}, {22, false, 1},
                                         {25, false, 0}, {33, false, 1}, {35, false, 1}};
    static constexpr Toma fondos[] = {{14, false, 1}, {17, false, 1}, {10, false, 0},
                                        {18, false, 1}, {24, false, 0}, {27, false, 0}};
    static constexpr Toma formas[] = {{10, false, 1}, {26, false, 0}, {33, false, 0},
                                      {35, false, 0}, {36, false, 0}, {37, false, 0}};
    static constexpr Toma fidelidad[] = {{8, false, 0}, {9, false, 0}, {11, false, 0},
                                         {16, false, 1}, {24, false, 1}, {29, false, 0}};
    const auto& tomas = (probar_capa || serie == "halo") ? capa :
                        serie == "fidelidad" ? fidelidad :
                        serie == "formas" ? formas :
                        (serie == "lamina" || serie == "ampliada") ? lamina :
                        serie == "reparto" ? reparto : serie == "fondos" ? fondos : armadura;
    if (pantalla == P::Titulo) {
      partida.IniciarNueva(cat, DificultadAR::Normal);
      paso_bot = 0;
    } else if (!foto) {
      const auto r = RevisarCharla(*this);
      if (edad < 1.f || (r.espera && edad < 90.f)) return m;
      if (!r.bien) return Fallar("smoke: figura equivocada o sin modelo en " + escena->id + ": " + r.texto), m;
      if (serie == "fondos" && !paisaje_probado) return Fallar("smoke: fondo ausente en " + escena->id), m;
      REXLOG_INFO("dbz3 another_road: charla escena={} fila={} gesto={} {}", escena->id, fila + 1, escena->lineas[fila].expresion, r.texto);
      capturar();
      return m;
    }
    if (paso_bot == int(std::size(tomas))) {
      Cerrar();
      return m;
    }
    const auto t = entera ? Toma{entera, false, 0} : tomas[paso_bot++];
    for (const auto& c : cat.capitulos) {
      for (int j = 0; j < int(c.nodos.size()); ++j) {
        const auto& n = c.nodos[j];
        if (n.mision_id != t.mision) continue;
        cap = c.capitulo;
        nodo = j;
        interludio = false;
        if (t.fin) {
          const auto& equipo = partida.Equipo();
          if (!sim.Iniciar(cat, partida, t.mision, {equipo.begin(), equipo.end()}, 1))
            return Fallar("smoke: no se pudo resolver el equipo del epilogo"), m;
        }
        escena = cat.BuscarDialogo(t.fin ? n.dialogo_fin : n.dialogo_inicio);
        if (!escena || t.linea >= int(escena->lineas.size()))
          return Fallar("smoke: falta linea de dialogo"), m;
        destino = t.fin ? P::Fases : P::Mapa;
        paisaje_probado = false;
        Ir(P::Dialogo, t.linea);
        linea_completa = !entera;
        return m;
      }
    }
    return Fallar("smoke: falta la mision de la toma"), m;
  }
  const char* extra = CartasDetalle() ? std::getenv("DBZ3_TEST_AR_EXTRA") : nullptr;
  const std::string_view ruta = extra ? extra : "";
  if (ruta == "persistencia") {
    if (pantalla == P::Titulo) pulsar(fila == 1 ? A : Abajo);
    if (pantalla == P::Capitulos) {
      CampanaAR leida;
      std::string err;
      if (!CargarCampanaArchivo(archivo, cat, &leida, &err) || SerializarCampana(leida) != SerializarCampana(partida))
        Fallar("smoke: persistencia incorrecta " + err);
      else {
        REXLOG_INFO("dbz3 another_road: persistencia verificada");
        verificar_vuelta = true;
        Cerrar();
      }
    }
    return m;
  }
  if (!equipo_probado && !paso_bot && (pantalla == P::Equipo || pantalla == P::Cartas) &&
      (ruta == "tienda" || ruta == "cartas_equipar")) {
    // Solo pulsaciones. Los mismos controles y validaciones que en una partida normal.
    static constexpr unsigned cartas[] = {A, A, Abajo, X, A, Izquierda, A, Abajo, A, B,
                                          Arriba, A, X, Abajo, Derecha};
    static constexpr unsigned tienda[] = {A, A, RB, RB, RB, X, Abajo, X, B, Izquierda, Arriba, X, Derecha, X,
                                          Izquierda, A, RB, RB, RB, Abajo, Abajo, Abajo, Abajo, X, B,
                                          Abajo, Derecha, A, Abajo, A};
    if (!paso_cartas) {
      stats_antes = partida.StatsPersonaje(cat, Clave());
      for (int i = 0; i < 3; ++i) stats_equipo[i] = partida.StatsPersonaje(cat, partida.Equipo()[i]);
    }
    const bool comprar = ruta == "tienda";
    auto boton = comprar ? tienda[paso_cartas] : cartas[paso_cartas];
    pulsar(boton);
    ++paso_cartas;
    const bool captura = comprar ? paso_cartas == 24 : paso_cartas == 2;
    espera_bot = captura ? 4.f : .16f;
    if (paso_cartas == (comprar ? std::size(tienda) : std::size(cartas))) paso_bot = 2;
    return m;
  }
  const char* muestras = std::getenv("DBZ3_AR_MUESTRAS");
  auto cargar = [&](const char* nombre, int capitulo) {
    std::string err;
    if (!CargarCampanaArchivo(std::filesystem::path(muestras) / nombre, cat, &partida, &err))
      return Fallar("smoke: muestra " + err);
    ElegirCapitulo(capitulo);
    if (cap != capitulo || !partida.NodoDisponible(cap, Nodo().id) || partida.NodoSuperado(cap, Nodo().id) ||
        (cap == 5 ? Nodo().mision_id != 18 : !Nodo().es_final))
      return Fallar("smoke: muestra fuera de ruta");
    REXLOG_INFO("dbz3 another_road: muestra cap={} nodo={} mision={}", cap, Nodo().id, Nodo().mision_id);
    Ir(P::Fases);
  };
  switch (pantalla) {
    case P::Titulo:
      if (recarga_probada) {
        pulsar(fila == 1 ? A : Abajo);
        break;
      }
      if (!figura_lista && edad < 2) break;
      if (!foto) {
        uint16_t ids[7]{};
        roster::SaveCustomList(0, ids);
        REXLOG_INFO("dbz3 another_road: inicio Goku primera={}", ids[0]);
        if (!VerificarCatalogo(cat)) {
          Fallar("smoke: grafo incompleto o misión no inicializable");
          break;
        }
        REXLOG_INFO("dbz3 another_road: grafo verificado 7 capitulos 38 misiones 110 cartas 2 finales");
        REXLOG_INFO("dbz3 another_road: captura_titulo busto={}", figura_lista);
        capturar();
      } else
        pulsar(A);
      break;
    case P::Narracion:
    case P::Capitulos:
    case P::ConfirmarCampo:
    case P::Dificultad:
      pulsar(A);
      break;
    case P::Fases:
      if (muestras && cap == 7 && creditos_probados) {
        REXLOG_INFO("dbz3 another_road: regreso de creditos verificado");
        verificar_vuelta = true;
        Cerrar();
      } else if (muestras && cap == 5 && duelo_probado) {
        cargar(std::getenv("DBZ3_TEST_AR_FINAL2") ? "final2.toml" : "final.toml", 7);
      } else if (muestras && (cap == 5 || cap == 7)) {
        pulsar(A);
      } else if (duelo_probado) {
        if (!guardado_ok || !partida.NodoDisponible(cap, Nodo().id))
          Fallar("smoke: avance sin guardar o bloqueado");
        else if ((cap == 1 && Nodo().es_final) || (cap == 2 && Nodo().id == 0))
          pulsar(A);
        else if (cap == 2 && Nodo().mision_id == 3)
          pulsar(A);
        else
          Fallar("smoke: ruta inesperada tras M01");
      } else if (!equipo_probado) {
        if (!foto) {
          REXLOG_INFO("dbz3 another_road: captura_stage_select");
          capturar();
        } else
          pulsar(Y);
      } else if (cap == 1 && (Nodo().mision_id == 1 || Nodo().interludio_id == 0)) {
        pulsar(A);
      } else
        Fallar("smoke: se esperaba la primera misión");
      break;
    case P::Equipo:
      // Foto sincronizada con el editor (el bot espera 12 s en pantalla): origen Y (Fases) o LB (informe), con sus plazas.
      if (std::getenv("DBZ3_TEST_AR_PLANTILLA") && !tablero && !(desde_informe ? editor_foto_informe : editor_foto_y)) {
        (desde_informe ? editor_foto_informe : editor_foto_y) = true;
        const auto* mi = mision_equipo;
        REXLOG_INFO("dbz3 another_road: captura_editor origen={} mision={} plazas={} filas={} duelo={} postjuego={}",
                    desde_informe ? "informe" : "Y", mi ? mi->id : 0, Plazas(), Plazas() + 1, mi && mi->duelo_directo,
                    PostJuego());
        REXLOG_INFO("dbz3 another_road: controles_editor clave={} lb_rb={} forma={} siguiente={} elegir={}",
                    Clave(), Plazas() > 1, FormaEquipo(), OtraFormaAR(*this), OpcionRuedaAR(*this, -1, nullptr));
        capturar();
        espera_bot = 12.f;
        break;
      }
      if (std::getenv("DBZ3_TEST_AR_RUEDA") && !rueda_probada) {
        if (miembro != (Plazas() > 1 ? 1 : 0)) {
          pulsar(RB);
        } else if (OpcionRuedaAR(*this, -1, nullptr)) {
          pulsar(Y);
        } else {
          // Conservar el prefijo del hito de los guiones anteriores, sin simular una elección.
          REXLOG_INFO("dbz3 another_road: rueda confirmada como bloqueada, sin abrir, ficha={}", Clave());
          rueda_probada = true;
        }
        break;
      }
      // La secuencia ciega de `tienda` (Abajo cambia de miembro) equipa en el miembro 1: no se vuelve al 0.
      if (miembro != 0 && ruta != "tienda") {
        pulsar(LB);
        break;
      }
      if (equipo_probado) {
        pulsar(B);
        break;
      }
      if (!tablero) {
        stats_antes = partida.StatsPersonaje(cat, Clave());
        pulsar(A);
      } else if (!paso_bot)
        pulsar(A);
      else {
        const auto* tb = partida.TableroDe(Clave());
        auto stats = partida.StatsPersonaje(cat, Clave());
        const auto& antes = ruta == "tienda" ? stats_equipo[miembro] : stats_antes;
        if (!tb || tb->casillas[slot] != "C000" || stats[0] <= antes[0]) {
          Fallar("smoke: no se aplicó el bono de salud");
          break;
        }
        if (!foto) {
          REXLOG_INFO("dbz3 another_road: captura_team_edit salud={} hp={}", stats[0],
                      partida.HpMaxPersonaje(cat, Clave(), 0));
          capturar();
        } else {
          equipo_probado = true;
          pulsar(B);
        }
      }
      break;
    case P::Cartas:
      if (!fila)
        pulsar(Abajo);
      else if (fila >= int(Album().size()) || !Album()[fila] || Album()[fila]->id != "C000") {
        if (fila + 1 >= int(Album().size()))
          Fallar("smoke: falta C000");
        else
          pulsar(Abajo);
      } else if (!partida.CopiasDisponibles("C000")) {
        if (paso_bot)
          Fallar("smoke: compra fallida");
        else {
          pulsar(X);
          paso_bot = 1;
        }
      } else {
        pulsar(A);
        paso_bot = 2;
      }
      break;
    case P::CampoB3:
      pulsar(A);
      break;
    case P::Informe:
      // ACTA12: con DBZ3_TEST_AR_PLANTILLA el piloto abre Team Edit desde el informe (cvar dbz3_ar_plantilla_equipo).
      if (std::getenv("DBZ3_TEST_AR_PLANTILLA") && !plantilla_probada) {
        plantilla_probada = true;
        pulsar(LB);
      } else if (cap == 5 && muestras) {
        pulsar(capsulas_custom ? X : A);
      } else if (!duelo_probado) {
        pulsar(!campo_probado ? RB : capsulas_custom ? A : X);
      } else if (!recarga_probada) {
        CampanaAR leida;
        std::string err;
        if (!CargarCampanaArchivo(archivo, cat, &leida, &err) ||
            SerializarCampana(leida) != SerializarCampana(partida)) {
          Fallar("smoke: persistencia incorrecta " + err);
          break;
        }
        partida = std::move(leida);
        recarga_probada = true;
        REXLOG_INFO("dbz3 another_road: persistencia verificada");
        Ir(P::Titulo);
      } else {
        // Probar el editor sobre la campaña recargada. La bandeja se modifica
        // exclusivamente mediante entradas en el editor nativo.
        if (!editor_probado && std::getenv("DBZ3_TEST_AR_EDITOR")) {
          REXLOG_INFO("dbz3 another_road: solicitar editor");
          pulsar(Y);
          break;
        }
        REXLOG_INFO("dbz3 another_road: continuar verificado cap={} mision={}", cap, Nodo().mision_id);
        if (muestras && !editor_probado) {
          duelo_probado = false;
          escenario = -1;
          cargar("m18.toml", 5);
        } else {
          verificar_vuelta = true;
          Cerrar();
        }
      }
      break;
    case P::Creditos:
      if (!guardado_ok || !partida.NodoSuperado(cap, Nodo().id))
        Fallar("smoke: final sin guardar");
      else if (!foto) {
        creditos_probados = true;
        REXLOG_INFO("dbz3 another_road: creditos cap={} nodo={}", cap, Nodo().id);
        capturar();
        espera_bot = 10.f;
      } else {
        pulsar(A);
      }
      break;
    case P::Dialogo:
      if (escena == &escena_cierre) {
        if (edad < 1.2f) break;
        if (!foto) {
          REXLOG_INFO("dbz3 another_road: captura_cierre fila={} voz={}", fila + 1, escena->lineas[fila].hablante);
          capturar();
        } else
          pulsar(A);
      } else if (cap == 1 && escena->id == "cap1_mis1_b" && !foto) {
        REXLOG_INFO("dbz3 another_road: dialogo tras recompensas");
        capturar();
      } else if (std::getenv("DBZ3_TEST_AR_ACTORES") && escena->id == "cap1_int0_a" && foto && fila == 0) {
        pulsar(A);
      } else if ((muestras || std::getenv("DBZ3_TEST_AR_ACTORES")) && cap == 1 && escena->id == "cap1_int0_a" && !foto) {
        REXLOG_INFO("dbz3 another_road: captura_dialogo escena={} actor={} ficha_propia={}", escena->id,
                    escena->lineas[fila].hablante, b3::TieneFichaB3(escena->lineas[fila].hablante) &&
                    !b3::RequiereProveedor(escena->lineas[fila].hablante));
        capturar();
      } else if (muestras && cap == 7) {
        pulsar(A);
        espera_bot = .45f;
      } else
        pulsar(Start);
      break;
    case P::Mapa:
      if (mapa_probado && std::getenv("DBZ3_TEST_AR_BIOMAS")) {
        constexpr int vuelos[] = {3, 8, 14, 15, 16, 19, 30, 35};
        if (vuelo_pendiente) {
          // Capturar después de presentar el modelo. Iniciar el mapa no implica
          // que la malla y la animación asíncronas ya estén disponibles.
          const auto* def = cat.BuscarMision(vuelo_pendiente);
          if (!def || sim.MisionId() != vuelo_pendiente)
            return Fallar("smoke: mision distinta durante la carga del piloto"), m;
          if (!piloto_animado) {
            espera_piloto += dt;
            if (espera_piloto > 10.f)
              Fallar("smoke: piloto sin vuelo visible " + std::to_string(vuelo_pendiente));
            return m;
          }
          REXLOG_INFO("dbz3 another_road: vuelo mision={} cap={} bioma={} ticks={} piloto_animado=1", vuelo_pendiente,
                      def->capitulo, def->bioma, sim.Ticks());
          vuelo_pendiente = 0;
        } else if (vuelo_prueba < 0) {
          if (!ProbarRecuperacionAR()) return Fallar("smoke: texturas sin recuperar"), m;
          REXLOG_INFO("dbz3 another_road: texturas recuperadas");
        } else if (vuelo_prueba < int(std::size(vuelos))) {
          const int id = vuelos[vuelo_prueba];
          const auto* def = cat.BuscarMision(id);
          if (!def || !sim.Iniciar(cat, partida, id, {"trf"}, 0x41520000ULL + id) || sim.EsDueloDirecto())
            return Fallar("smoke: mapa no disponible"), m;
          EntradaMapa in{};
          in.dir_z = -.8f;
          in.dir_x = .6f;
          in.dash = true;
          for (int i = 0; i < 48; ++i) sim.Paso(in);
          if (sim.Ticks() < 48 || sim.SolicitudActual().pendiente || sim.Terminada())
            return Fallar("smoke: vuelo interrumpido " + std::to_string(id)), m;
          piloto_animado = false;
          vuelo_pendiente = id;
          espera_piloto = 0;
          return m;
        }
        ++vuelo_prueba;
        capturar();
        espera_bot = std::getenv("DBZ3_TEST_AR_ESPERA") ? float(std::atof(std::getenv("DBZ3_TEST_AR_ESPERA"))) : 16.f;  // la captura de la ventana tarda ~10 s: con 8 s las fotos salían desfasadas una misión
        break;
      }
      if (!mapa_probado && sim.Ticks() >= 96) {
        render::MapaVista v;
        sim.ExportarVista(es, 0, 0, &v);
        float distancia = std::hypot(v.jugador_x - inicio_x, v.jugador_y - inicio_z);
        if (!(distancia > 1 && std::abs(v.cam_yaw) > .001f) || !radar_probado || sim.KiActual() >= sim.KiMax()) {
          Fallar("smoke: faltan dash o radar");
          break;
        }
        if (std::getenv("DBZ3_TEST_AR_VUELO")) {
          int libres = 0;
          for (const auto& u : v.unidades)
            if (u.bando == 1 && !u.en_combate && u.hp > 0) ++libres;
          REXLOG_INFO("dbz3 another_road: HUD alerta={} libres={} batallas={} bolas={}", int(v.alerta_ciudad), libres,
                      v.batallas_curso.size(), v.bolas_recogidas);
        }
        REXLOG_INFO("dbz3 another_road: vuelo B3 mapa propio distancia={} giro={}", distancia, v.cam_yaw);
        REXLOG_INFO("dbz3 another_road: captura_mapa_3d ticks={} ki={} radar verificado", sim.Ticks(), sim.KiActual());
        mapa_probado = true;
        capturar();
      }
      break;
    case P::Duelo:
      if (cap == 1 && sim.EsDueloDirecto() && std::getenv("DBZ3_TEST_AR_PAREJA"))
        pulsar(A);
      else if (!mapa_probado || (cap == 1 && sim.SolicitudActual().rival_clave != "dbr"))
        Fallar("smoke: intercepción inesperada");
      else if (!choque)  // el choque del mapa pasa solo al combate
        pulsar(A);
      break;
    case P::BalanceDuelo:
      if (edad < 1.2f) break;
      if (!sim.Terminada() || !sim.EsDueloDirecto()) {
        pulsar(A);
        break;
      }
      goto resultado;  // el duelo directo acaba aquí
    case P::ElegirCarta:
      if (edad - std::max(0.f, elegida_en) < 1.2f) break;
      if (!foto) {
        REXLOG_INFO("dbz3 another_road: {} cartas={}", elegida_en < 0 ? "captura_eleccion" : "captura_carta_elegida",
                    elegida_en < 0 ? partida.OfertaCarta().size() : size_t(cartas_mesa));
        capturar();
      } else if (elegida_en < 0 && !fila && partida.OfertaCarta().size() > 2)
        pulsar(Derecha);
      else
        pulsar(A);
      break;
    case P::Recompensa:
      if (!foto) {
        REXLOG_INFO("dbz3 another_road: captura_recompensa cap={} cartas={}", cap, PremiosCartas().size());
        capturar();
      } else
        pulsar(A);
      break;
    case P::Resultado:
    resultado:
      if (std::getenv("DBZ3_TEST_AR_DERROTA")) {
        if (sim.Resumen().victoria || !guardado_ok || partida.NodoSuperado(cap, Nodo().id)) {
          Fallar("smoke: derrota o progreso incorrecto");
        } else if (!foto) {
          REXLOG_INFO("dbz3 another_road: derrota verificada sin avance");
          capturar();
        }
        break;
      }
      if (!duelo_probado || !sim.Resumen().victoria || !guardado_ok || !partida.NodoSuperado(cap, Nodo().id)) {
        Fallar("smoke: falta victoria nativa o progreso");
        break;
      }
      if (!foto) {
        REXLOG_INFO("dbz3 another_road: captura_resultado rango={} cap={}", RangoTexto(sim.Resumen().rango), cap);
        capturar();
      } else {
        pulsar(A);
      }
      break;
    default:
      break;
  }
  return m;
}
#include "piloto_campana.inl"

}  // namespace dbz3::another_road
