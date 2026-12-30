// Incluido desde tagteam_panel.cpp. Todo el dibujo y la navegación son locales.
#include "escenario_alt.h"
#include "../escenarios.h"
#include "../mods_opcionales.h"
#include <string_view>

REXCVAR_DEFINE_BOOL(dbz3_escenario_alt, false, "DBZ3/Mods",
                    "Selector de escenarios y música mejorado | Enhanced stage and music selector");

namespace dbz3::ingame::escenario_alt {

bool Solicitada() { return REXCVAR_GET(dbz3_escenario_alt); }
bool Activa() { return Ahora() - visto.load() < 400 && !Online(); }
// Conservamos el fondo, las piezas laterales y el carrusel de la escena.
bool SinMarcoLateral() { return false; }

namespace {
constexpr int columnas = 3, pagina = columnas * 5, filas = 8;
constexpr uint16_t arriba = 0x10, derecha = 0x20, abajo = 0x40, izquierda = 0x80,
                   anterior = 0x100, siguiente = 0x200, foco = 0xC01,
                   atras = 0x1000, circulo = 0x2000, aceptar = 0x4000, filtro = 0x8000;
constexpr const char* fuentes[] = {"", "", "b3", "b2", "iw", "b1", "t3", "propia"};
constexpr const char* etiquetas[] = {"Original", "", "B3", "B2", "IW", "B1", "T3", ""};
constexpr const char* origenes[] = {"", "B3", "B2", "IW", "B1", "Mods"};

constexpr bool Incluye(int grupo, std::string_view origen) {
  if (!grupo) return true;
  for (int i = 1; i < 5; ++i) if (origen == origenes[i]) return grupo == i;
  return grupo == 5;
}
constexpr int Paginas(int n) { return n > 0 ? (n - 1) / pagina + 1 : 1; }
constexpr int Mover(int i, int d, int n) { return n ? (i + n + d % n) % n : 0; }
constexpr int Navegar(int i, uint16_t b, int n) {
  if (n <= 1) return 0;
  if (b & (anterior | siguiente))
    return std::min(n - 1, Mover(i / pagina, b & anterior ? -1 : 1, Paginas(n)) * pagina + i % pagina);
  if (b & arriba) return i >= columnas ? i - columnas : i + (n-1-i) / columnas * columnas;
  if (b & abajo) return i + columnas < n ? i + columnas : i % columnas;
  return Mover(i, b & izquierda ? -1 : b & derecha ? 1 : 0, n);
}
static_assert(Paginas(18) == 2 && Paginas(301) == 21 && Paginas(1001) == 67);
static_assert(Navegar(14, siguiente, 18) == 17 && Navegar(0, anterior, 1001) == 990);
static_assert(Incluye(0, "IW") && Incluye(1, "B3") && Incluye(2, "B2") && Incluye(3, "IW") &&
              Incluye(4, "B1") && Incluye(5, "SB") && Incluye(5, "Mod") && !Incluye(5, "B3"));
static_assert([] {
  for (int n : {1, 2, 15, 16, 18, 301, 1001})
    for (int i = 0; i < n; ++i)
      if (Navegar(Navegar(i, abajo, n), arriba, n) != i || Navegar(i, siguiente, n) >= n) return false;
  return true;
}());

const char* Etiqueta(int tab) {
  if (tab == 1) return T::T("Aleatoria", "Random");
  if (tab == 7) return T::T("Propia", "Custom");
  return etiquetas[tab];
}
int Fuente(std::string_view f) {
  for (int t = 2; t < 8; ++t) if (f == fuentes[t]) return t;
  return f.empty() ? 0 : 7;  // los mods con [pistas] también se pueden elegir
}
std::string Duracion(double segundos) {
  const int s = int(segundos + .5);
  char tiempo[24];
  std::snprintf(tiempo, sizeof tiempo, "%02d:%02d", s/60, s%60);
  return tiempo;
}
std::string Titulo(const musica::Pista& p) {
  const auto sep = p.nombre.find(" - ");
  return Fuente(p.fuente) == 7 || sep == std::string::npos ? p.nombre : p.nombre.substr(sep + 3);
}

struct Panel {
  uint64_t sesion = 0, revision = 0;
  bool musical = false;
  int grupo = 0, cursor = 0, tab = 0, fila = 0, inicio = 0;
  std::vector<Registro> campos;
  std::vector<musica::Pista> pistas;
  std::vector<int> visibles;
  std::vector<std::string> azar;
  std::string guardada, valor;
  std::minstd_rand dados{unsigned(Ahora())};

  void Filtrar(const Foto& f, int id) {
    campos = {{-1, -1}};
    cursor = 0;
    for (const auto& r : *f.lista) {
      if (!Incluye(grupo, escenarios::Origen(r.id))) continue;
      if (r.id == id) cursor = int(campos.size());
      campos.push_back(r);
    }
  }
  int Cantidad() const { return tab == 0 ? 1 : tab == 1 ? int(azar.size()) : int(visibles.size()); }
  void FuenteActual(int indice = -1) {
    inicio = fila = 0;
    visibles.clear();
    if (tab < 2) return;
    for (int i = 0; i < int(pistas.size()); ++i) {
      if (Fuente(pistas[i].fuente) != tab) continue;
      if (i == indice) fila = int(visibles.size());
      visibles.push_back(i);
    }
  }
  void Abrir(const Foto& f) {
    sesion = f.sesion;
    revision = f.revision;
    grupo = 0;
    musical = false;
    Filtrar(f, f.registro);
    musica::RefrescarPistas();
    pistas = musica::Pistas();
    azar = {""};
    for (const auto& p : pistas)
      if (std::find(azar.begin(), azar.end(), p.fuente) == azar.end()) azar.push_back(p.fuente);
    const auto o = musica::OpcionActual();
    tab = o.modo == musica::Modo::kFija ? Fuente(o.fuente) : o.modo == musica::Modo::kAleatoria ? 1 : 0;
    FuenteActual(musica::IndiceActual());
    if (tab == 1)
      for (int i = 0; i < int(azar.size()); ++i) if (azar[i] == o.fuente) fila = i;
    valor.clear();
  }
  void Previa(Orden& evento) {
    evento.cambiar_audio = true;
    if (!musical || !Cantidad() || !tab) return;
    if (tab == 1) {
      auto p = musica::Elegir({musica::Modo::kAleatoria, azar[fila], -1, {}, {}}, dados());
      if (p.entrada >= 0) evento.previa = std::make_shared<musica::Pista>(std::move(p));
    } else evento.previa = std::make_shared<musica::Pista>(pistas[visibles[fila]]);
  }
  void Elegir(Orden& evento) const {
    if (!Cantidad()) return;
    if (!tab) evento.guardar = Guardar::Original;
    else if (tab == 1) {
      evento.guardar = Guardar::Aleatoria;
      evento.fuente = azar[fila];
    } else {
      evento.guardar = Guardar::Fija;
      evento.fija = std::make_shared<musica::Pista>(pistas[visibles[fila]]);
    }
  }
  void Control(const Foto& f, uint16_t b, Orden& evento) {
    if (b & foco || (musical && b & (atras | circulo))) {
      musical = !musical;
      Previa(evento);
    } else if (musical) {
      if (b & (izquierda | derecha)) {
        tab = Mover(tab, b & izquierda ? -1 : 1, 8);
        FuenteActual();
        Previa(evento);
      } else if (b & (arriba | abajo | anterior | siguiente)) {
        fila = Mover(fila, b & arriba ? -1 : b & abajo ? 1 : b & anterior ? -filas : filas, Cantidad());
        Previa(evento);
      } else if (b & aceptar) Elegir(evento);
    } else {
      if (b & filtro) {
        grupo = (grupo + 1) % 6;
        Filtrar(f, campos[cursor].id);
      }
      cursor = Navegar(cursor, b, int(campos.size()));
      if (b & atras) evento.confirmar = atras;
      else if ((b & (aceptar | circulo)) && campos.size() > 1) {
        evento.azar = cursor == 0;
        if (evento.azar) cursor = 1 + dados() % (campos.size() - 1);
        evento.confirmar = (b & circulo) && campos[cursor].variante >= 0 ? circulo : aceptar;
      }
    }
    const auto& r = campos[cursor];
    evento.registro = evento.confirmar == circulo ? r.variante : r.id;
    inicio = std::clamp(inicio, std::max(0, fila - filas + 1), fila);
  }
};

struct Vista {
  ImDrawList* dl;
  S::Area a;
  static const char* BotonVariante() { return S::IconosMando()=="playstation" ? "\xE2\x97\x8B" : "B"; }
  void Texto(float x, float y, float tam, float ancho, const std::string& texto, bool oro = false) const {
    S::MenuTextB3(dl, a.At(x,y), tam*a.s, texto.c_str(), oro, false, ancho*a.s);
  }
  void Tarjeta(float x, float y, float w, float h, bool elegida, bool foco_activo) const {
    const auto p = a.At(x,y), q = a.At(x+w,y+h);
    const auto azul = IM_COL32(29,88,157,250), marino = IM_COL32(10,33,83,250);
    dl->AddRectFilledMultiColor(p, q, azul, azul, marino, marino);
    if (elegida && foco_activo) S::Highlight(dl,p,q,float(ImGui::GetTime()));
    dl->AddRect(p,q,elegida ? IM_COL32(255,211,70,255) : IM_COL32(122,184,239,210),
                4*a.s, 0, (elegida ? 3.f : 1.f)*a.s);
  }
  void Dibujar(const Panel& s, const char* titulo = nullptr) const {
    const auto fondo = S::Img("hub/fondo_tagteam");
    auto fondo_ancho = a;
    const auto imagen = S::GuestImage(ImGui::GetIO());
    fondo_ancho.p0 = imagen.p0;
    fondo_ancho.p1 = imagen.p1;
    S::Backdrop(dl,fondo_ancho,fondo && fondo.w > fondo.h*1.5f ? "hub/fondo_tagteam" : nullptr);
    S::Banner(dl,a,titulo ? titulo : T::T("Duelo local", "Local Duel"));
    S::Frame(dl,a.At(-147,134),a.At(655,764),a.s);
    S::Frame(dl,a.At(669,134),a.At(1347,764),a.s);
    Texto(254,173,35,670,T::T("ESCENARIOS","STAGES"),!s.musical);
    Texto(1008,173,35,580,T::T("MÚSICA DE COMBATE","BATTLE MUSIC"),s.musical);
    for (int i=0; i<6; ++i) {
      const float x=-115+i*124.f;
      Tarjeta(x,207,118,39,i==s.grupo,!s.musical);
      Texto(x+59,226,22,106,i ? origenes[i] : T::T("Todos","All"),i==s.grupo);
    }
    const int pag=s.cursor/pagina;
    for (int i=0; i<pagina && pag*pagina+i<int(s.campos.size()); ++i) {
      const int j=pag*pagina+i;
      const auto& r=s.campos[j];
      const float x=-115+(i%columnas)*248.f, y=263+(i/columnas)*80.f;
      Tarjeta(x,y,241,72,j==s.cursor,!s.musical);
      Texto(x+120,y+23,19,218,r.id < 0 ? "?" : escenarios::Origen(r.id) +
            (r.variante >= 0 ? std::string("  ·  ") + BotonVariante() : ""),true);
      Texto(x+120,y+48,25,224,r.id < 0 ? T::T("Aleatorio","Random") : escenarios::Nombre(r.id),j==s.cursor);
    }
    const int v=s.campos[s.cursor].variante;
    Texto(254,685,24,720,v >= 0 ? std::string(BotonVariante())+"  ·  "+escenarios::Nombre(v) :
          s.campos.size()==1 ? T::T("Sin escenarios","No stages") :
          std::to_string(s.campos.size()-1)+T::T(" escenarios"," stages"));
    Texto(254,720,22,560,std::string(S::IconosMando()=="playstation" ? "L2   " : "LT   ")+std::to_string(pag+1)+" / "+std::to_string(Paginas(int(s.campos.size())))+(S::IconosMando()=="playstation" ? "   R2" : "   RT"),true);

    for (int i=0; i<8; ++i) {
      const float x=701+i%4*155.f, y=207+i/4*42.f;
      Tarjeta(x,y,150,38,i==s.tab,s.musical);
      Texto(x+75,y+19,22,134,Etiqueta(i),s.tab==i);
    }
    if (!s.Cantidad()) Texto(1008,470,25,570,T::T("Fuente no instalada","Source not installed"));
    for (int i=s.inicio; i<std::min(s.Cantidad(),s.inicio+filas); ++i) {
      const float y=306+(i-s.inicio)*49.f;
      Tarjeta(701,y,606,45,i==s.fila,s.musical);
      if (s.tab<2) {
        const auto label=!s.tab ? T::T("Música del juego","Game music") :
            !i ? T::T("Todas las fuentes","All sources") :
            s.azar[i].starts_with("mod:") ? s.azar[i].c_str()+4 : Etiqueta(Fuente(s.azar[i]));
        Texto(1004,y+22,23,560,label,i==s.fila);
      } else {
        const auto& p=s.pistas[s.visibles[i]];
        Texto(745,y+22,19,72,p.fuente.starts_with("mod:") ? "Mod" : Etiqueta(s.tab),true);
        Texto(1001,y+22,23,424,Titulo(p),i==s.fila);
        Texto(1260,y+22,20,76,Duracion(p.segundos));
      }
    }
    if (s.Cantidad()) Texto(1008,720,22,500,std::to_string(s.fila+1)+" / "+std::to_string(s.Cantidad()),true);
    Texto(600,800,26,1350,std::string(T::T("En combate  ·  ","In battle  ·  "))+s.guardada,true);
    std::vector<std::pair<const char*,const char*>> ayuda{{"LB",""},{"RB",T::T("Panel / Tab","Panel / Tab")},
        {s.musical ? "LT" : "X",s.musical ? T::T("Lista","List") : T::T("Filtro","Filter")},
        {"A",s.musical ? T::T("Guardar","Save") : T::T("Elegir","Select")},
        {"B",(s.musical || titulo) ? "" : T::T("Variante","Variant")},
        {"Y",T::T("Volver","Back")}};
    S::HelpLine(dl,a.At(600,853),30*a.s,ayuda);
  }
};
}  // namespace

// Consumidor local del selector del port. Sin publicar órdenes para el Duelo.
bool ElegirParaHistoria(ImGuiIO& io, bool abrir, int inicial, uint16_t botones, int& campo) {
  static Foto f;
  static Panel panel;
  if (abrir) {
    auto lista = std::make_shared<std::vector<Registro>>();
    for (int i = 0; i < escenarios::Total(); ++i) lista->push_back({i, -1});
    f.lista = lista;
    f.registro = inicial;
    panel.Abrir(f);
  }
  if ((botones & circulo) && !panel.musical) botones = atras;
  Orden e;
  panel.Control(f, botones, e);
  if (e.guardar == Guardar::Original) musica::SeleccionarOriginal();
  else if (e.guardar == Guardar::Aleatoria) musica::SeleccionarAleatoria(e.fuente);
  else if (e.fija) musica::SeleccionarPista(*e.fija);
  if (abrir || e.guardar != Guardar::Nada) panel.guardada = musica::TextoEleccion();
  if (e.confirmar) {
    if (e.confirmar != atras) campo = e.registro;
    return true;
  }
  auto area = S::GameArea(io);
  const float ancho = S::GuestImage(io).Size().x;
  if (ancho < 1520 * area.s) {
    const auto centro = area.At(600,450);
    area.s = ancho / 1520;
    area.p0 = ImVec2(centro.x - 600*area.s, centro.y - 450*area.s);
    area.p1 = area.At(1200,900);
  }
  if (area.s > 0) Vista{ImGui::GetForegroundDrawList(), area}.Dibujar(panel, "Another Road");
  return false;
}

bool Tick(ImGuiIO&, bool libre) {
  if (libre && Activa()) {
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) salto = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) salto = 1;
  }
  return false;  // la escena y el sonido siguen en mn_StageSel
}
}  // namespace dbz3::ingame::escenario_alt
