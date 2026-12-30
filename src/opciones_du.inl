// Panel «Opciones/Ayuda» de Universo Dragon: SELECT en su menu y en el mapa de las historias oficiales.
// Cada cambio opcional de esas historias con su ON/OFF y, en el mapa, la ayuda del juego.
// Lo incluye whatif.cpp (mismo mando, mismos sonidos). No sale en un What-If ni en la historia del Heroe.
namespace dbz3::settings { void SaveUserSettings(); }   // launcher/settings.h
REXCVAR_DECLARE(int32_t, dbz3_historia_companero);
REXCVAR_DECLARE(bool, dbz3_historia_trajes);
REXCVAR_DEFINE_BOOL(dbz3_du_auto_equip, true, "DBZ3/Mods", "What-If: automatically equip new capsules");
REXCVAR_DEFINE_BOOL(dbz3_du_extra_notices, true, "DBZ3/Mods", "What-If: show extra notices such as inventory full");

namespace dbz3::opciones_du {
namespace {
using namespace dbz3::whatif;
constexpr uint16_t kSelect = 0x0001, kDerecha = 0x0020, kIzquierda = 0x0080;
constexpr dbz3::GA kVentanaAyuda = dbz3::GA(0x8245F230) + -12;   // *(…) = H; H+0 != 0: la ayuda del juego esta abierta (hub_menu.cpp)
enum { kEquipo, kTrajes, kAutoEquip, kAvisos, kAyudaJuego };
// En el mapa oficial solo se muestran los ajustes aplicables y la ayuda nativa.
int Filas(bool mapa) { return mapa ? 3 : 4; }
int Fila(int i, bool mapa) { return mapa && i == 2 ? kAyudaJuego : i; }
std::atomic<bool> g_abierto{false}, g_en_mapa{false};
std::atomic<int> g_sel{0};
std::atomic<int64_t> g_visto{-100000};   // ultimo cuadro en que SELECT abre el panel (o esta abierto)
std::atomic<int> g_faltan{99};            // cuadros enteros pintados sin pasar por Cuadro(): el pie se va con la pantalla, no por reloj
bool g_pedir_ayuda = false, g_cambios = false;   // hilo del juego

int Equipo() { return std::clamp(int(REXCVAR_GET(dbz3_historia_companero)), 0, 2); }   // 0 no, 1 solo se ve, 2 tambien pelea

// Leer() solo trae las direcciones: aqui tambien vale la palanca izquierda (+26/+27, arriba negativo), un paso por empujon.
uint16_t Palanca(uint8_t* base) {
  static uint16_t antes = 0;
  const uint32_t p = Mando(base);
  const int x = int8_t(REX_LOAD_U8(p + 26)), y = int8_t(REX_LOAD_U8(p + 27));
  const uint16_t d = y < -60 ? kArriba : y > 60 ? kAbajo : x < -60 ? kIzquierda : x > 60 ? kDerecha : 0;
  return std::exchange(antes, d) == d ? 0 : d;
}

void Quieto(uint8_t* base) {   // ni botones ni palancas para el juego de debajo
  const uint32_t p = Mando(base);
  Callar(base);
  REX_STORE_U32(p + 24, 0);
  for (uint32_t o = 108; o <= 114; o += 2) REX_STORE_U16(p + o, 0);
}

class PanelOpciones : public rex::ui::ImGuiDialog {
 public:
  explicit PanelOpciones(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}
  void OnDraw(ImGuiIO& io) override {
    using T = const char*;
    // En el menu, mientras el juego lo pinte (como la fila «What-If»); en el mapa, mientras lea el mando.
    const bool en_mapa = g_en_mapa;
    const float luz = g_luz, ve = en_mapa ? 1.f : 1 - g_tapa;
    if ((en_mapa ? g_faltan > 1 : g_sin_menu > 1) || luz <= 0 || ve <= 0 || dbz3::GameDimmed() || dbz3::OverlayOpen()) return;
    auto* dl = ImGui::GetForegroundDrawList();
    const S::Area a = S::GameArea(io);
    const T titulo = dbz3::i18n::T("Opciones/Ayuda", "Options/Help");
    if (!g_abierto) {   // el pie: el sitio y el tamano del "BACK : Ayuda" del menu principal
      const int n0 = dl->VtxBuffer.Size;
      S::HelpLine(dl, a.At(1010, 862), 40 * a.s, {{"BACK", titulo}});
      for (int i = n0; i < dl->VtxBuffer.Size; ++i) {   // se oscurece y se tapa con el menu
        const ImVec4 c = ImGui::ColorConvertU32ToFloat4(dl->VtxBuffer[i].col);
        dl->VtxBuffer[i].col = ImGui::ColorConvertFloat4ToU32({c.x * luz, c.y * luz, c.z * luz, c.w * ve});
      }
      return;
    }
    const bool mapa = en_mapa, trajes = REXCVAR_GET(dbz3_historia_trajes);
    const int equipo = Equipo();
    const int puesto = g_sel, sel = Fila(puesto, mapa);
    const S::Imagen g = S::GuestImage(io);
    dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 6, 26, 130));
    const float t = float(ImGui::GetTime()), y0 = mapa ? 250.f : 210.f, paso = mapa ? 84.f : 74.f;
    const int n = Filas(mapa);
    S::Frame(dl, a.At(130, y0), a.At(1070, y0 + 60 + paso * float(n)), a.s);
    S::Banner(dl, a, titulo);
    const T filas[] = {dbz3::i18n::T("Tag Team en las historias", "Tag Team in stories"), dbz3::i18n::T("Trajes corregidos", "Corrected outfits"),
                       dbz3::i18n::T("Autoequipar cápsulas", "Auto-equip capsules"),
                       dbz3::i18n::T("Avisos extra", "Extra notices"),
                       dbz3::i18n::T("Ayuda", "Help")};
    for (int k = 0; k < n; ++k) {
      const int i = Fila(k, mapa);
      const float y = y0 + 30 + paso * (float(k) + .5f);
      if (i == sel) S::Highlight(dl, a.At(160, y - 36), a.At(1040, y + 36), t);
      if (i == kAyudaJuego) { S::MenuText(dl, a.At(600, y), 50 * a.s, filas[i], i == sel, false, 800 * a.s); continue; }
      S::MenuText(dl, a.At(430, y), 50 * a.s, filas[i], i == sel, false, 510 * a.s);
      const T no = dbz3::i18n::T("No", "No");
      const bool activo = i == kAutoEquip ? REXCVAR_GET(dbz3_du_auto_equip)
                        : i == kAvisos ? REXCVAR_GET(dbz3_du_extra_notices) : trajes;
      const T valor = i != kEquipo ? (activo ? dbz3::i18n::T("Sí", "Yes") : no)
                    : equipo == 0 ? no
                    : equipo == 1 ? dbz3::i18n::T("Solo visible", "Visible only") : dbz3::i18n::T("Funcional", "Playable");
      S::MenuText(dl, a.At(865, y), 50 * a.s, valor, i == sel, false, 320 * a.s);
    }
    const T dice = sel == kAyudaJuego ? dbz3::i18n::T("La ayuda del juego, con los controles del mapa.", "The game's own help, with the map controls.")
                 : sel == kAutoEquip ? dbz3::i18n::T("What-If: equipa automáticamente las cápsulas nuevas.", "What-If: automatically equip new capsules.")
                 : sel == kAvisos ? dbz3::i18n::T("What-If: muestra avisos extra, como el de inventario lleno.", "What-If: show extra notices, such as a full inventory.")
                 : sel == kEquipo && equipo == 0 ? dbz3::i18n::T("Las historias del juego, como siempre: sin compañero.", "The game's stories as they always were: no partner.")
                 : sel == kEquipo && equipo == 1 ? dbz3::i18n::T("Un compañero vuela contigo en algunas historias del juego, pero no pelea: los combates son como siempre.",
                                                                 "A partner flies with you in some of the game's stories but does not fight: battles stay as they always were.")
                 : sel == kEquipo ? dbz3::i18n::T("Un compañero vuela contigo en algunas historias del juego y pelea a tu lado. En combate se nota desde el siguiente.",
                                                  "A partner flies with you in some of the game's stories and fights by your side. In battle, it applies from the next fight.")
                 : dbz3::i18n::T("Desde el próximo combate, los luchadores llevan la ropa de esa época de la historia.",
                                 "Fighters wear outfits from that point in the story starting with the next battle.");
    S::Speech(dl, a.At(130, 610), a.At(1070, 800), a.s, dice);
    if (sel == kAyudaJuego) S::mode::Help(dl, a, {{"A", dbz3::i18n::T("Abrir ayuda", "Open help")}, {"B", dbz3::i18n::T("Atrás", "Back")}});
    else S::mode::Help(dl, a, {{"A", dbz3::i18n::T("Cambiar", "Change")}, {"B", dbz3::i18n::T("Atrás", "Back")}});
  }
};
}  // namespace

// Cada cuadro, ANTES de que el juego lea el mando. Con el panel abierto le deja el mando a cero.
void Cuadro(PPCContext& ctx, uint8_t* base, bool mapa) {
  static bool pedido = false;
  if (!std::exchange(pedido, true))
    dbz3::launcher::DeferUi([] {
      if (auto* rt = rex::Runtime::instance(); rt && rt->imgui_drawer()) new PanelOpciones(rt->imgui_drawer());
    });
  if (std::exchange(g_pedir_ayuda, false) && mapa) {   // fila «Ayuda»: ahora si le llega su SELECT al juego
    REX_STORE_U16(Mando(base) + 14, kSelect);
    return;
  }
  if (const uint32_t h = REX_LOAD_U32(kVentanaAyuda); h && REX_LOAD_U32(h)) { g_faltan = 99; g_abierto = false; g_pedir_ayuda = false; return; }
  const int64_t ahora = Ms();
  if (ahora - g_visto.exchange(ahora) > 1000) g_abierto = false, g_pedir_ayuda = false;
  if (g_sel >= Filas(mapa)) g_sel = 0;   // antes que g_en_mapa: el hilo de dibujo lee los dos
  g_en_mapa = mapa, g_faltan = 0;
  Botones b = Leer(base);
  b.repite = REX_LOAD_U16(Mando(base) + 18) | Palanca(base);   // sin +114: al callarlo, el juego lo da por nuevo en cada cuadro
  if (!g_abierto) {
    if (!(b.pulsado & kSelect)) return;
    g_sel = 0, g_abierto = true;
    Sonido(ctx, base, kAceptar);
    Quieto(base);
    return;
  }
  Quieto(base);
  const int n = Filas(mapa), puesto = g_sel, sel = Fila(puesto, mapa);
  if (b.pulsado & (kTriangulo | kCirculo | kSelect | kStart)) {
    Sonido(ctx, base, kAtras);
    g_abierto = false;
  } else if (sel == kAyudaJuego && (b.pulsado & kCruz)) {
    g_abierto = false, g_pedir_ayuda = true;   // el sonido lo pone la ventana del juego
  } else if (sel != kAyudaJuego && ((b.pulsado & kCruz) || (b.repite & (kDerecha | kIzquierda)))) {
    Sonido(ctx, base, kAceptar);
    if (sel == kEquipo) REXCVAR_SET(dbz3_historia_companero, (Equipo() + ((b.repite & kIzquierda) && !(b.pulsado & kCruz) ? 2 : 1)) % 3);   // OFF -> solo visible -> funcional
    else if (sel == kTrajes) REXCVAR_SET(dbz3_historia_trajes, !REXCVAR_GET(dbz3_historia_trajes));
    else if (sel == kAutoEquip) REXCVAR_SET(dbz3_du_auto_equip, !REXCVAR_GET(dbz3_du_auto_equip));
    else if (sel == kAvisos) REXCVAR_SET(dbz3_du_extra_notices, !REXCVAR_GET(dbz3_du_extra_notices));
    g_cambios = true;
  } else if (b.repite & (kArriba | kAbajo)) {
    Sonido(ctx, base, kMover);
    g_sel = (puesto + ((b.repite & kAbajo) ? 1 : n - 1)) % n;
  }
  if (!g_abierto && std::exchange(g_cambios, false)) {
    REXLOG_INFO("dbz3 opciones DU: companero {} trajes {} autoequip {} avisos {}", REXCVAR_GET(dbz3_historia_companero),
                REXCVAR_GET(dbz3_historia_trajes), REXCVAR_GET(dbz3_du_auto_equip), REXCVAR_GET(dbz3_du_extra_notices));
    dbz3::launcher::DeferUi([] { dbz3::settings::SaveUserSettings(); });
  }
}
}  // namespace dbz3::opciones_du
