// dbz3 - Modo Heroe, CAC-12 (maqueta resultados/CAC12_maqueta, aprobada por el usuario el 11/12): dos pantallas del creador.
//   * «Pruébatelo»: rejilla de caras de los cuerpos nativos de B3; mover el cursor viste al heroe con ese cuerpo (la
//     vista previa de siempre), izquierda/derecha cambia de traje, BACK de conjunto, X/Y de paleta y START compara tintes.
//   * «Modo foto»: solo el fondo y el personaje, sin HUD; cruceta y LT/RT giran, arriba/abajo y la rueda acercan.
// Entradas desde el creador (solo con dbz3_cac12_pantallas): A en la fila Traje abre Pruébatelo; RS tras la ultima camara
// abre el modo foto. Pruebas: DBZ3_TEST_HEROE_PANTALLA=pruebatelo|foto (rpg.cpp) abre cada una sin la cvar.
// Se incluye en heroe_ui.cpp tras heroe_v2_creador.inl (usa FiguraV2, Ficha, PedirVista, Cara).
namespace {
REXCVAR_DEFINE_BOOL(dbz3_cac12_pantallas, true, "DBZ3/Mods", "CaC: try-on grid and photo mode in the creator (CAC-12)");

int g_cac12 = 0;   // 0 nada, 1 Pruébatelo, 2 modo foto
bool ProbandoTrajeCac12() { return g_cac12 == 1; }
// Las cuatro zonas B3 viajan en "partes" tanto en la ficha como en las recetas.
// La primera opción conserva incluso los tintes editados que aún no se han guardado.
struct PaletaPt {
  const char *es, *en;
  C::Hsv zonas[4];
};
constexpr PaletaPt kPaletasPt[] = {
    {"Mis colores", "My colors", {}},
    {"Sin tintes", "No dyes", {}},
    {"Tormenta", "Storm", {{216, 50, -12}, {222, 20, -44}, {194, 50, 30}, {210, -65, 36}}},
    {"Brasa", "Ember", {{8, 62, 8}, {8, -56, -52}, {39, 68, 34}, {6, 48, -12}}},
    {"Jade", "Jade", {{154, 44, -8}, {168, 24, -40}, {46, 48, 24}, {164, -42, -30}}},
    {"Eclipse", "Eclipse", {{265, 36, -22}, {250, -34, -52}, {310, 52, 18}, {271, 44, 8}}},
    {"Glaciar", "Glacier", {{196, -78, 55}, {201, 36, 4}, {189, 30, 42}, {216, 36, -26}}},
    {"Obsidiana", "Obsidian", {{220, -60, -55}, {220, -68, -36}, {42, 64, 34}, {40, 54, 6}}},
};
constexpr int kNumPaletasPt = int(std::size(kPaletasPt));
// El catálogo local sólo garantiza estos donantes en el cuerpo 0, traje 0.
// Son las mismas ranuras editables que en las pestañas de ropa y pelo.
struct ConjuntoPt {
  const char *es, *en;
  int pelo, prendas[4];
};
constexpr ConjuntoPt kConjuntosPt[] = {
    {"Espadachín", "Swordfighter", 6, {392, 392, -1, 392}},
    {"Melena libre", "Long mane", 9, {416, 416, -1, 416}},
    {"Guardia real", "Royal guard", 2, {424, 424, -1, 424}},
    {"Explorador", "Scout", 3, {99, -1, -1, 99}}};

int FamiliaPt(int id) {
  return dbz3::piezas_raza::FamiliaPropia(dbz3::razas_b3::Familia(id), id);
}
bool DisponiblePt(const ConjuntoPt& c) {
  for (int i = 0; i < 4; ++i) {
    if (c.prendas[i] < 0) continue;
    const auto& lista = CatalogoDonantesB3()[i];
    if (std::none_of(lista.begin(), lista.end(), [&](const auto& d) {
          return d.aprobada && d.fid == c.prendas[i];
        })) return false;
  }
  return true;
}
int SiguientePt(int id, int traje, int actual) {
  if (FamiliaPt(id))
    return REXCVAR_GET(dbz3_cac_piezas_raza) && !dbz3::razas_b3::Experimental() ? (actual + 1) % 3 : 0;
  if (id || traje || H::Xv2PiezasActivas()) return 0;
  for (int i = actual; i < int(std::size(kConjuntosPt)); ++i)
    if (DisponiblePt(kConjuntosPt[i])) return i + 1;
  return 0;
}
const char* NombrePt(int id, int indice) {
  if (!indice) return T::T("Mi conjunto", "My outfit");
  if (const int familia = FamiliaPt(id)) {
    const auto& c = dbz3::piezas_raza::Conjuntos(familia)[indice - 1];
    return T::T(c.es, c.en);
  }
  const auto& c = kConjuntosPt[indice - 1];
  return T::T(c.es, c.en);
}
void AplicarConjuntoPt(C::Heroe& h, int id, int indice) {
  if (indice) h.mod20.clear();
  if (!indice) return;
  if (const int familia = FamiliaPt(id))
    return dbz3::piezas_raza::Vestir(familia, h.orig, indice);
  const auto& c = kConjuntosPt[indice - 1];
  h.pelo = c.pelo;
  h.pelo_fid_cac2 = -1;
  h.ropa = 0;
  for (int& pieza : h.orig) pieza = -1;  // el montaje mixto tendría prioridad sobre las prendas B3
  std::copy_n(c.prendas, 4, h.b3_piezas);
  for (auto& capa : h.capas) if (capa.parte != 3) capa = {};
}
struct Pruebatelo {
  std::vector<int> ids;
  int sel = 0, traje = 0, cuerpo0 = 0, traje0 = 0;
  int paleta = 0, ultima = 0, conjunto = 0;
  bool plantilla_inicial = false;
  C::Heroe vista;
  Z::Sesion inicio{}, sesion_vista{};
} g_pt;
double g_foto_t0 = 0;
constexpr int kColsPt = 6;

void AplicarPaletaPt(C::Heroe& h, int indice) {
  if (indice) std::copy_n(kPaletasPt[indice].zonas, 4, h.parte);
}

void VestirPt() {
  auto& pt = g_pt;
  const int id = pt.ids[pt.sel];
  pt.traje = std::clamp(pt.traje, 0, H::TrajesDeId(id) - 1);
  if (pt.paleta) pt.ultima = pt.paleta;
  // El mismo cambio de anfitrión que al confirmar, sobre una copia. No dejar
  // cuerpo, materiales ni colores provisionales en la ficha entre fotogramas.
  pt.vista = Ficha();
  std::swap(pt.vista, Ficha());
  if (id != pt.cuerpo0 || pt.traje != pt.traje0) H::PonerCuerpo(id, pt.traje, true);
  AplicarConjuntoPt(Ficha(), id, pt.conjunto);
  AplicarPaletaPt(Ficha(), pt.paleta);
  pt.sesion_vista = Z::Capturar();
  Z::Restaurar(pt.inicio);
  std::swap(pt.vista, Ficha());
  PedirVista(id, pt.traje);
  REXLOG_INFO("dbz3 heroe: CAC-12: pruebatelo {} ({}) traje {}/{} paleta {}", id, M::Nombre(id), pt.traje + 1, H::TrajesDeId(id), pt.paleta);
}

void CerrarPt(bool poner) {
  const int id = g_pt.ids[g_pt.sel], tr = g_pt.traje;
  if (poner && (id != g_pt.cuerpo0 || tr != g_pt.traje0 || g_pt.paleta || g_pt.conjunto)) {
    if (id == g_pt.cuerpo0 || H::PermiteCambioProfundo()) {
      std::optional<C::AspectoCreador> antes;
      if (g_historial_creador && id == g_pt.cuerpo0) antes.emplace(Ficha(), g_pt.traje0);
      if (id != g_pt.cuerpo0 || tr != g_pt.traje0) H::PonerCuerpo(id, tr, true);
      AplicarConjuntoPt(Ficha(), id, g_pt.conjunto);
      AplicarPaletaPt(Ficha(), g_pt.paleta);
      // El historial sólo conoce el traje, no la raza del anfitrión.
      if (id != g_pt.cuerpo0) g_historial_creador.reset();
      RegistrarAspecto(antes, Ficha());
      g_codigo_ficha.clear(); g_codigo_texto.clear(); g_receta_armada = -1;
      REXLOG_INFO("dbz3 heroe: CAC-12: pruebatelo: ponerselo {} ({}) traje {} paleta {}", id, M::Nombre(id), tr + 1, g_pt.paleta);
    } else {
      if (Editor100()) g_z.aviso = T::T("Para cambiar de cuerpo necesitas un deseo.","You need a wish to change body.");
      REXLOG_INFO("dbz3 heroe: CAC-12: pruebatelo: cuerpo cerrado, se queda el de antes");
    }
  } else {
    REXLOG_INFO("dbz3 heroe: CAC-12: pruebatelo: {}", poner ? "sin cambios" : "cancelado");
  }
  PedirVista(H::Cuerpo(), H::Traje());
  g_pt = {};
  g_cac12 = 0;
}

// =====================================================================================================================
// VESTUARIO (H2 rework, contrato v1, interruptor dbz3_vestuario en src/cac/vestuario.cpp)
// Pantalla por zonas estilo Ultimate Tenkaichi: columna de zonas a la izquierda, luchador grande a la derecha (nada
// encima de el) con camara que se acerca a la zona, lista viva, colores por canal/forma, animacion, conjuntos del juego
// y del jugador. Todo el arte es del juego (fondo del creador, peana, letra y marcos) o el modelo 3D del heroe.
// Con dbz3_vestuario apagado (o sin catalogo) no se ejecuta nada de esto: Pruebatelo sigue igual.
// =====================================================================================================================
struct VestEstado {
  bool abierto = false;
  int vista = 0;            // 0 zonas, 1 lista de piezas, 2 colores, 3 conjuntos
  int fila = 0;             // fila elegida en la vista actual
  int zona = -1;            // 0..9 en vista de piezas o colores
  int forma = 0;            // 0 base, 1..7
  int canal_fila = 0;       // 0..nc-1 canales, nc = fila "Colores rapidos"
  int canal_sel = 0;        // ultimo canal elegido (para rapidos)
  int rapido = 0;
  int scroll = 0, scroll_conj = 0;
  double t_ant = 0;
  bool nombre_abierto = false;
  std::string nombre_txt;
  int nombre_cur = 0;
  int nombre_accion = 0;    // 0 guardar el vestuario actual, 1 cambiar nombre
  int nombre_propio = -1;
  std::string nombre_viejo;
  bool borrar_abierto = false;
  int borrar_propio = -1;
  std::string borrar_nombre;
  int vista_origen = 0, fila_origen = 0;
  C::Heroe entrada;
  std::string zona_antes, color_antes;
  std::string modelo_antes;
  C::Hsv pelo_zona, ojos_zona;
  MO::VestuarioModelo modelo;
  std::string args_catalogo;
  C::Hsv pelo_c1_antes, pelo_c2_antes, ojos_antes, piel_antes;
  int forma_antes = 0, anim_antes = 0;
  int giro_forma_pendiente = 0;
  double anim_t0_antes = 0;
  bool salir_abierto = false;
  std::string aviso;
  double aviso_t = -1e9;
  double cambio_t = 0;
  std::vector<const dbz3::vestuario::Pieza*> piezas;
  std::vector<dbz3::vestuario::Conjunto> conjuntos;
};
VestEstado g_vest;
constexpr float kVestX0 = 40, kVestX1 = 760, kVestY0 = 160, kVestY1 = 762;
constexpr float kVestFila0 = 248, kVestPaso = 55;
constexpr int kVestFilas = 9;

int VestIdioma() {
  const std::string_view l = T::LangCode();
  if (l == "es") return 0;
  if (l == "en") return 1;
  if (l == "fr") return 2;
  if (l == "de") return 3;
  if (l == "it") return 4;
  if (l == "ja") return 5;
  if (l == "pt") return 6;
  return 1;
}
const std::string& VestNombre(const std::string (&n)[dbz3::vestuario::kIdiomas]) { return n[VestIdioma()]; }
std::string VestFormaLabel(int f) {
  if (f <= 0) return T::T("Base", "Base");
  static const char* const kNom[7][2] = {{"Kaioken", "Kaioken"}, {"Super Saiyan", "Super Saiyan"}, {"SSJ2", "SSJ2"},
                                         {"SSJ3", "SSJ3"},     {"SSJ4", "SSJ4"},             {"Forma 6", "Form 6"},
                                         {"Forma 7", "Form 7"}};
  const int i = std::clamp(f, 1, 7) - 1;
  return T::T(kNom[i][0], kNom[i][1]);
}
std::string VestAnimLabel(int t) {
  switch (t) {
    case 0: return T::T("Quieto", "Idle");
    case 1: return T::T("Andar", "Walking");
    case 2: return T::T("Golpe", "Punch");
    case 3: return T::T("Cargar ki", "Charge ki");
    case 4: return T::T("Victoria", "Victory pose");
    case 5: return T::T("Transformación", "Transformation");
    default: return std::string(T::T("Animación ", "Animation ")) + Num(t);
  }
}
bool VestEsRopa(int ui) { return (ui >= 0 && ui <= 4) || ui == 7; }
const MO::VestuarioModelo::Lista& VestGrupo(int ui) {
  return g_vest.modelo.GrupoDe(ui == 5 ? MO::Cabeza : ui == 6 ? MO::Rostro : ui == 8 ? MO::Expresion : MO::Cola);
}
dbz3::vestuario::Zona VestZonaApi(int ui) {
  switch (ui) {
    case 0: return dbz3::vestuario::kTorso;
    case 1: return dbz3::vestuario::kPiernas;
    case 2: return dbz3::vestuario::kManos;
    case 3: return dbz3::vestuario::kPies;
    case 4: return dbz3::vestuario::kCabeza;
    default: return dbz3::vestuario::kExtras;
  }
}
std::string VestZonaLabel(int ui) {
  if (!VestEsRopa(ui)) {
    const auto& g = VestGrupo(ui);
    return T::T(g.es.c_str(), g.en.c_str());
  }
  switch (ui) {
    case 0: return T::T("Torso", "Torso");
    case 1: return T::T("Piernas", "Legs");
    case 2: return T::T("Manos", "Gloves");
    case 3: return T::T("Pies", "Boots");
    case 4: return T::T("Cabeza", "Head");
    default: return T::T("Extras", "Accessories");
  }
}
void VestAviso(const std::string& s, double ahora) {
  g_vest.aviso = s;
  g_vest.aviso_t = ahora;
}
ImU32 VestHex(const std::string& s) {
  if (s.size() != 7 || s[0] != '#') return 0;
  unsigned v = 0;
  for (int i = 1; i < 7; ++i) {
    const char c = s[size_t(i)];
    const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return 0;
    v = (v << 4) | unsigned(d);
  }
  return IM_COL32((v >> 16) & 255, (v >> 8) & 255, v & 255, 255);
}
bool Guardar100();
bool VestValidarEstilo(double ahora) {
  if (!MO::BuscaEstiloHumano(Ficha().mod20) || Guardar100()) return true;
  VestAviso(g_z.aviso, ahora);
  return false;
}

bool VestGuardarDisco() {
  if (C::Guardar(C::RutaPorDefecto())) return true;
  REXLOG_WARN("dbz3 vestuario: no se pudo guardar cac.toml");
  return false;
}

bool VestZonaVisible(int ui, int cuerpo) {
  if (ui==9 && Ficha().mod20.starts_with("1:saiyan:")) return false;  // Se elige en Crear sin perder el Taller.
  if (!VestEsRopa(ui)) return !VestGrupo(ui).piezas.empty();
  return !dbz3::vestuario::Piezas(VestZonaApi(ui), cuerpo).empty();
}
std::vector<int> VestFilasZonas() {
  std::vector<int> filas;
  filas.push_back(-1);
  for (int ui = 0; ui < 10; ++ui)
    if (VestZonaVisible(ui, H::Cuerpo())) filas.push_back(ui);
  return filas;
}
int VestNumOpciones(int ui) {
  if (VestEsRopa(ui)) return 1 + int(g_vest.piezas.size());
  return std::max(1, int(VestGrupo(ui).piezas.size()));
}
std::string VestEtiquetaOpcion(int ui, int idx) {
  if (VestEsRopa(ui)) {
    if (idx <= 0 || idx > int(g_vest.piezas.size())) return T::T("Base", "Base");
    return VestNombre(g_vest.piezas[size_t(idx - 1)]->nombre);
  }
  const auto& opciones = VestGrupo(ui).piezas;
  if (idx < 0 || idx >= int(opciones.size())) return T::T("Base", "Base");
  const auto& opcion = opciones[size_t(idx)];
  return T::T(opcion.es.c_str(), opcion.en.c_str());
}
int VestIndiceActual(int ui) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    const auto* p = dbz3::vestuario::Puesta(h.vestuario, VestZonaApi(ui));
    if (!p || !p->Vale(H::Cuerpo())) return 0;
    for (int i = 0; i < int(g_vest.piezas.size()); ++i)
      if (g_vest.piezas[size_t(i)]->id == p->id) return i + 1;
    return 0;
  }
  return VestGrupo(ui).actual;
}
std::string VestValorZona(int ui) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    const auto* p = dbz3::vestuario::Puesta(h.vestuario, VestZonaApi(ui));
    return p && p->Vale(H::Cuerpo()) ? VestNombre(p->nombre) : std::string(T::T("Base", "Base"));
  }
  return VestEtiquetaOpcion(ui, VestIndiceActual(ui));
}
std::string VestValorConjuntos() {
  auto& h = Ficha();
  const std::string v = dbz3::vestuario::Limpio(h.vestuario);
  if (v.empty()) return T::T("Base", "Base");
  for (const auto& c : dbz3::vestuario::Conjuntos(H::Cuerpo()))
    if (dbz3::vestuario::Limpio(c.vestuario) == v) return VestNombre(c.nombre);
  return T::T("Personalizado", "Custom");
}
void VestAplicarOpcion(int ui, int idx) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    const std::string id = idx > 0 && idx <= int(g_vest.piezas.size()) ? g_vest.piezas[size_t(idx - 1)]->id : std::string();
    dbz3::vestuario::Poner(h.vestuario, VestZonaApi(ui), id);
    return;
  }
  const auto& opciones = VestGrupo(ui).piezas;
  if (idx < 0 || idx >= int(opciones.size())) return;
  const auto& c = Banco20();
  if (!c.Admite(opciones[size_t(idx)].id)) return;
  h.mod20 = opciones[size_t(idx)].id;
  g_vest.modelo.Preparar(c, h);
}
void VestVolverAZonas(int ui) {
  g_vest.vista = 0;
  g_vest.scroll = 0;
  const auto filas = VestFilasZonas();
  g_vest.fila = 0;
  for (int i = 0; i < int(filas.size()); ++i)
    if (filas[size_t(i)] == ui) g_vest.fila = i;
}
void VestAbrirZona(int ui, double ahora) {
  auto& h = Ficha();
  g_vest.vista = 1;
  g_vest.zona = ui;
  g_vest.scroll = 0;
  g_vest.zona_antes = h.vestuario;
  g_vest.modelo_antes = h.mod20;
  g_vest.pelo_zona = h.pelo_c1;
  g_vest.ojos_zona = h.ojos_c;
  if (VestEsRopa(ui)) g_vest.piezas = dbz3::vestuario::Piezas(VestZonaApi(ui), H::Cuerpo());
  g_vest.fila = VestIndiceActual(ui);
  g_vest.cambio_t = ahora;
  g_vest.aviso.clear();
  REXLOG_INFO("dbz3 vestuario: zona {} abierta ({} opciones)", VestZonaLabel(ui).c_str(), VestNumOpciones(ui));
}
int VestNumCanales(int ui) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    const auto* p = dbz3::vestuario::Puesta(h.vestuario, VestZonaApi(ui));
    return std::clamp(p ? int(p->canales.size()) : 1, 1, 4);
  }
  return 1;
}
std::string VestCanalLabel(int ui, int c) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    const auto* p = dbz3::vestuario::Puesta(h.vestuario, VestZonaApi(ui));
    if (p && c >= 0 && c < int(p->canales.size()) && !p->canales[size_t(c)].empty()) {
      const std::string& s = p->canales[size_t(c)];
      const size_t k = s.find('|');
      return k == std::string::npos ? s : std::string(T::T(s.substr(0, k).c_str(), s.substr(k + 1).c_str()));
    }
    return c == 0 ? std::string(T::T("Color", "Color")) : std::string(T::T("Color", "Color")) + " " + Num(c + 1);
  }
  return VestGrupo(ui).iris ? T::T("Ojos", "Eyes") : T::T("Color de pelo", "Hair color");
}
ImU32 VestCanalFabrica(int ui, int c) {
  if (!VestEsRopa(ui)) return 0;
  const auto* p = dbz3::vestuario::Puesta(Ficha().vestuario, VestZonaApi(ui));
  if (p && c >= 0 && c < int(p->rgb.size())) return VestHex(p->rgb[size_t(c)]);
  return 0;
}
C::Hsv VestColor(int ui, int canal, int forma) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) return dbz3::vestuario::Color(h.vestuario, VestZonaApi(ui), canal, forma);
  return VestGrupo(ui).iris ? h.ojos_c : h.pelo_c1;
}
void VestPonerColor(int ui, int canal, int forma, C::Hsv c) {
  auto& h = Ficha();
  if (VestEsRopa(ui)) {
    dbz3::vestuario::PonerColor(h.vestuario, VestZonaApi(ui), canal, forma, c);
    return;
  }
  if (VestGrupo(ui).iris) h.ojos_c = c;
  else h.pelo_c1 = c;
}
bool VestZonaTienePieza(int ui) {
  if (ui < 0) return false;
  if (!VestEsRopa(ui)) return VestGrupo(ui).tinte;
  const auto* p = dbz3::vestuario::Puesta(Ficha().vestuario, VestZonaApi(ui));
  return p && p->Vale(H::Cuerpo());
}
void VestAbrirColores(int ui, double ahora) {
  if (!VestEsRopa(ui) && !VestZonaTienePieza(ui)) return;
  if (!VestZonaTienePieza(ui)) {
    VestAviso(T::T("Elige una pieza primero.", "Choose a piece first."), ahora);
    return;
  }
  auto& h = Ficha();
  g_vest.vista_origen = g_vest.vista;
  g_vest.fila_origen = g_vest.fila;
  g_vest.vista = 2;
  g_vest.zona = ui;
  g_vest.canal_fila = 0;
  g_vest.canal_sel = 0;
  g_vest.rapido = 0;
  g_vest.color_antes = h.vestuario;
  g_vest.pelo_c1_antes = h.pelo_c1;
  g_vest.pelo_c2_antes = h.pelo_c2;
  g_vest.ojos_antes = h.ojos_c;
  g_vest.piel_antes = h.piel_c;
  g_vest.cambio_t = ahora;
  g_vest.aviso.clear();
  REXLOG_INFO("dbz3 vestuario: colores de {} (forma {})", VestZonaLabel(ui).c_str(), g_vest.forma);
}
void VestRecargarConjuntos() { g_vest.conjuntos = dbz3::vestuario::Conjuntos(H::Cuerpo()); }
void VestAbrirConjuntos(double ahora) {
  g_vest.vista = 3;
  g_vest.fila = 0;
  g_vest.scroll_conj = 0;
  VestRecargarConjuntos();
  g_vest.cambio_t = ahora;
  g_vest.aviso.clear();
  REXLOG_INFO("dbz3 vestuario: conjuntos ({} para el cuerpo {})", g_vest.conjuntos.size(), H::Cuerpo());
}
void VestCiclarForma(int d, double ahora, bool terminado = false) {
  auto args = ArgsFormasCac2();
  if (args != g_vest.args_catalogo) {
    if (terminado) {
      // La prenda o el modelo cambiaron mientras se leía el catálogo.
      g_vest.giro_forma_pendiente = 0;
      return;
    }
    g_vest.args_catalogo = std::move(args);
    g_caps_cac2.fill(-1);
  }
  if (g_caps_cac2[0] < 0) LeerCatalogoFormasCac2(g_vest.args_catalogo);
  if (g_caps_cac2[0] < 0) {
    const std::string trabajo = "cat_" + ClaveFicha(g_vest.args_catalogo + ";cac2_catalogo=1");
    g_vest.giro_forma_pendiente = !terminado && !Fallida(trabajo) ? d : 0;
    VestAviso(g_estado_forma_cac2, ahora);
    return;
  }
  if (g_vest.giro_forma_pendiente) g_vest.aviso.clear();
  g_vest.giro_forma_pendiente = 0;
  int f = g_vest.forma;
  for (int k = 0; k < 8; ++k) {
    f = (f + d + 8) % 8;
    if (g_caps_cac2[size_t(f)] >= 0) break;
  }
  if (f == g_vest.forma) return;
  g_vest.forma = f;
  g_forma_cac2 = f;
  g_vest.cambio_t = ahora;
  REXLOG_INFO("dbz3 vestuario: forma {} ({})", f, VestFormaLabel(f).c_str());
}
void VestCiclarAnim(double ahora) {
  if (g_tipos_v2.empty()) return;
  const auto it = std::upper_bound(g_tipos_v2.begin(), g_tipos_v2.end(), g_anim_v2);
  g_anim_v2 = it == g_tipos_v2.end() ? g_tipos_v2.front() : *it;
  g_anim_t0 = ahora;
  REXLOG_INFO("dbz3 vestuario: animacion {} ({})", g_anim_v2, VestAnimLabel(g_anim_v2).c_str());
}
int VestPropioIdx(int fila) {
  int k = 0;
  for (int i = 0; i < fila - 1 && i < int(g_vest.conjuntos.size()); ++i)
    if (g_vest.conjuntos[size_t(i)].propio) ++k;
  return k;
}
void VestAbrirNombre(int accion, int propio, const std::string& viejo, double ahora) {
  g_vest.nombre_abierto = true;
  g_vest.nombre_accion = accion;
  g_vest.nombre_propio = propio;
  g_vest.nombre_viejo = viejo;
  if (accion == 0) {
    const std::string base = T::T("Mi conjunto", "My outfit");
    std::string nom = base;
    for (int n = 2; n < 99; ++n) {
      bool existe = false;
      for (const auto& c : g_vest.conjuntos)
        if (c.propio && c.nombre[0] == nom) existe = true;
      if (!existe) break;
      nom = base + " " + Num(n);
    }
    g_vest.nombre_txt = nom;
  } else {
    g_vest.nombre_txt = viejo;
  }
  g_vest.nombre_cur = 0;
  g_vest.cambio_t = ahora;
}
void VestRecargarConjuntosCon(const std::string& buscar) {
  VestRecargarConjuntos();
  for (int i = 0; i < int(g_vest.conjuntos.size()); ++i)
    if (g_vest.conjuntos[size_t(i)].propio && g_vest.conjuntos[size_t(i)].nombre[0] == buscar) {
      g_vest.fila = i + 1;
      return;
    }
}
void VestAceptarNombre(double ahora) {
  std::string nom = g_vest.nombre_txt;
  while (!nom.empty() && nom.front() == ' ') nom.erase(nom.begin());
  while (!nom.empty() && nom.back() == ' ') nom.pop_back();
  if (nom.empty()) {
    VestAviso(T::T("Escribe un nombre.", "Type a name."), ahora);
    return;
  }
  while (nom.size() > 24) BorrarLetra(nom);
  if (g_vest.nombre_accion == 0 || nom != g_vest.nombre_viejo) {
    for (const auto& c : g_vest.conjuntos)
      if (c.propio && c.nombre[0] == nom) {
        VestAviso(T::T("Ya tienes un conjunto con ese nombre.", "You already have an outfit with this name."), ahora);
        return;
      }
  }
  auto& h = Ficha();
  if (g_vest.nombre_accion == 0) {
    if (!VestValidarEstilo(ahora)) return;
    const bool ok = dbz3::vestuario::GuardarConjunto(nom, h.vestuario);
    g_vest.nombre_abierto = false;
    if (ok) {
      VestRecargarConjuntosCon(nom);
      VestAviso(T::T("Conjunto guardado.", "Outfit saved."), ahora);
      REXLOG_INFO("dbz3 vestuario: conjunto guardado '{}' ({})", nom.c_str(), h.vestuario.c_str());
    } else {
      VestAviso(T::T("No se pudo guardar (máximo 12).", "Could not save (maximum 12)."), ahora);
      REXLOG_WARN("dbz3 vestuario: no se pudo guardar el conjunto '{}'", nom.c_str());
    }
    return;
  }
  if (nom == g_vest.nombre_viejo) {
    g_vest.nombre_abierto = false;
    return;
  }
  const bool ok = dbz3::vestuario::RenombrarConjunto(g_vest.nombre_propio, nom);
  g_vest.nombre_abierto = false;
  if (ok) {
    VestRecargarConjuntosCon(nom);
    VestAviso(T::T("Nombre cambiado.", "Renamed."), ahora);
    REXLOG_INFO("dbz3 vestuario: conjunto renombrado");
  } else {
    VestAviso(T::T("No se pudo cambiar el nombre.", "Could not rename."), ahora);
    VestRecargarConjuntos();
  }
}
void VestBorrarPropio(int propio, const std::string& nombre, double ahora) {
  if (dbz3::vestuario::BorrarConjunto(propio)) {
    VestRecargarConjuntos();
    g_vest.fila = std::clamp(g_vest.fila, 0, int(g_vest.conjuntos.size()));
    g_vest.scroll_conj = std::clamp(g_vest.scroll_conj, 0, std::max(0, int(g_vest.conjuntos.size()) + 1 - kVestFilas));
    VestAviso(T::T("Conjunto borrado.", "Outfit deleted."), ahora);
    REXLOG_INFO("dbz3 vestuario: conjunto borrado '{}'", nombre.c_str());
  } else {
    VestAviso(T::T("No se pudo borrar.", "Could not delete."), ahora);
  }
}
void VestCerrar(bool guardar, double ahora) {
  auto& h = Ficha();
  if (!guardar) {
    h = g_vest.entrada;
    REXLOG_INFO("dbz3 vestuario: cancelado (vuelve el vestuario de la entrada, sin guardar)");
  } else {
    if (!VestValidarEstilo(ahora)) return;
    if (!VestGuardarDisco()) {
      VestAviso(T::T("No se pudo guardar.", "Could not save."), ahora);
      return;
    }
    if (g_historial_creador)
      g_historial_creador->RegistrarSiCambio(C::AspectoCreador(g_vest.entrada, H::Traje()), h, H::Traje());
    REXLOG_INFO("dbz3 vestuario: guardar y salir (vestuario='{}')", h.vestuario.c_str());
  }
  g_forma_cac2 = g_vest.forma_antes;
  g_anim_v2 = g_vest.anim_antes;
  g_anim_t0 = g_vest.anim_t0_antes;
  g_vista_v2 = 0;
  g_vest = VestEstado{};
  g_pt = {};
  g_cac12 = 0;
  (void)ahora;
}
void AbrirVestuario() {
  auto& h = Ficha();
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  g_vest = VestEstado{};
  if (!g_vest.modelo.Preparar(Banco20(), h)) return;
  g_vest.abierto = true;
  g_vest.entrada = h;
  g_vest.forma = 0;
  g_vest.forma_antes = g_forma_cac2;
  g_forma_cac2 = 0;
  g_vest.anim_antes = g_anim_v2;
  g_vest.anim_t0_antes = g_anim_t0;
  g_anim_v2 = 0;
  g_anim_t0 = ahora;
  g_vest.t_ant = ahora;
  g_vest.cambio_t = ahora;
  g_giro = 0.0f;
  g_vista_v2 = -1;
  g_caps_cac2.fill(-1);
  // El catálogo sólo hace falta al pedir otra forma. Al abrir puede ocupar
  // el intérprete que necesita la primera prenda.
  g_cac12 = 1;
  REXLOG_INFO("dbz3 vestuario: abierto (cuerpo {}, vestuario='{}')", H::Cuerpo(), h.vestuario.c_str());
}
void VestAsegurarScroll(int total, int visibles, int& scroll, int sel) {
  if (sel < scroll) scroll = sel;
  if (sel >= scroll + visibles) scroll = sel - visibles + 1;
  scroll = std::clamp(scroll, 0, std::max(0, total - visibles));
}

CamPreview VestCamara(int ui) {
  switch (ui) {
    case 0: return {"torso", 4.0f, 1.55f, 0.49f, 0.67f};
    case 1: return {"piernas", 4.0f, 1.42f, 0.48f, 0.32f};
    case 2: return {"manos", 4.0f, 1.42f, 0.49f, 0.62f};
    case 3: return {"pies", 5.0f, 1.50f, 0.48f, 0.15f};
    case 4: return {"cabeza", 4.0f, 1.15f, 0.45f, 0.88f};
    case 5:
    case 8:
    case 6: return {"rostro", 4.0f, 0.95f, 0.40f, 0.91f};
    case 9:
    case 7: return {"extras", 5.0f, 1.95f, 0.55f, 0.56f};
    default: return {"general", 5.0f, 2.10f, 0.55f, 0.50f};
  }
}
bool VestDibujarFigura(ImDrawList* dl, const S::Area& q, double ahora) {
  const int ui = g_vest.vista == 1 || g_vest.vista == 2 ? g_vest.zona : -1;
  // De cerca la caja llega al borde de la pantalla: si no, el cuerpo sale cortado en el aire. Peana donde caen los pies.
  const CamPreview cam = VestCamara(ui);
  const float cx = 1180.0f, alto = ui < 0 ? 680.0f : 800.0f, ancho = ui < 0 ? alto * 342.0f / 464.0f : 740.0f;
  const float y0 = ui < 0 ? 800.0f - 0.94f * alto : 0.0f;
  const float pies = ui < 0 ? 800.0f : y0 + alto * 0.5f * (1.0f + cam.target / (cam.dist * std::tan(cam.fov * 0.5f)));
  VistaElegida v;
  if (g_vest.forma > 0) {
    g_forma_cac2 = g_vest.forma;
    v = VistaFormaCac2();
  } else {
    g_forma_cac2 = 0;
    v = ElegirVista(true);
  }
  if (pies < 860.0f) v2::Peana(dl, q, cx, pies, 500);
  bool pintada = false;
  if (v.m3) {
    g_tipos_v2.clear();
    for (const auto& an : v.m3->anims)
      if (std::find(g_tipos_v2.begin(), g_tipos_v2.end(), an.tipo) == g_tipos_v2.end()) g_tipos_v2.push_back(an.tipo);
    std::sort(g_tipos_v2.begin(), g_tipos_v2.end());
    const double t_anim = g_anim_fijo >= 0 ? g_anim_fijo / 60.0 : ahora - g_anim_t0;
    const auto& cuadro = MallaCuadro(*v.m3, g_anim_v2, t_anim);
    const bool vista100 = !CuerpoUT() && REXCVAR_QUERY(bool, dbz3_cac100_vista);
    const bool combate = vista100 || (!CuerpoUT() && REXCVAR_QUERY(bool, dbz3_cac_modelo_b3));
    dbz3::ps2::LuzCombate luz = combate ? LuzPreviaCombate() : dbz3::ps2::LuzCombate{};
    luz.por_pixel = vista100;
    if (Activo20()) luz.brillo = 0.f;   // como en el editor: el pase aditivo no pasa por la profundidad por pixel
    dbz3::ps2::PonerLuzCombate(combate ? &luz : nullptr);
    dl->PushClipRect(q.At(800, 0), q.At(1600, 900), false);
    pintada = Pintar3D(dl, *v.m3, q.At(cx - ancho * 0.5f, y0), q.At(cx + ancho * 0.5f, y0 + alto),
                       g_giro * 6.2831853f / 8.0f, &MallaConOcultas(*v.m3, cuadro), &cam, 20.0f, vista100, false);
    dl->PopClipRect();
    dbz3::ps2::PonerLuzCombate(nullptr);
  }
  if (!pintada) {
    g_tipos_v2.clear();
    if (v.p) PintarTira(dl, q, v.p, cx - 240, 170, cx + 240, pies + 6);
    else if (Activo20()) {
      // La cara de la plantilla del juego no es la de la ficha modular.
      const char* mensaje = v.aviso.empty() ? PreparandoGuerrero() : v.aviso.c_str();
      v2::Texto(dl, q, cx, 430, v2::kLetraFila, mensaje, 1, 0, true, false, 550);
    }
    else Cara(dl, q, CuerpoUT() ? H::EstiloId() : H::Cuerpo(), cx, 430, 240);
  }
  const bool ocupado = HayGenerando();
  if (!v.aviso.empty() && !ocupado && ahora - g_vest.cambio_t > 1.0) VestAviso(v.aviso, ahora);   // fallo de verdad
  return ocupado;
}

void VestDibujarPanel(ImDrawList* dl, const S::Area& q, float t) {
  v2::Panel(dl, q, kVestX0, kVestY0, kVestX1, kVestY1);
  if (g_vest.vista == 0) {
    const auto filas = VestFilasZonas();
    g_vest.fila = std::clamp(g_vest.fila, 0, std::max(0, int(filas.size()) - 1));
    v2::Texto(dl, q, kVestX0 + 32, kVestY0 + 36, v2::kLetraPeque, H::NombreCuerpo(), 0, 2, false, false, 350);
    const std::string der = std::string(T::T("Forma", "Form")) + ": " + VestFormaLabel(g_vest.forma);
    v2::Texto(dl, q, kVestX1 - 32, kVestY0 + 36, v2::kLetraPeque, der, 2, 2, false, false, 300);
    VestAsegurarScroll(int(filas.size()), kVestFilas, g_vest.scroll, g_vest.fila);
    const int fin = std::min(int(filas.size()), g_vest.scroll + kVestFilas);
    for (int i = g_vest.scroll; i < fin; ++i) {
      const float y = kVestFila0 + kVestPaso * float(i - g_vest.scroll);
      const bool sel = i == g_vest.fila;
      if (sel) v2::Franja(dl, q, kVestX0 + 18, y - 26, kVestX1 - 18, y + 26, t);
      const int ui = filas[size_t(i)];
      const std::string lab = ui < 0 ? std::string(T::T("Conjuntos", "Costumes")) : VestZonaLabel(ui);
      const std::string val = ui < 0 ? VestValorConjuntos() : VestValorZona(ui);
      v2::Etiqueta(dl, q, kVestX0 + 38, y, v2::kLetraFila - 2, lab, sel, 245);
      v2::Texto(dl, q, kVestX0 + 300, y, v2::kLetraFila - 2, val, 0, 0, false, false, kVestX1 - 300 - 34);
    }
    return;
  }
  if (g_vest.vista == 1) {
    const int ui = g_vest.zona;
    const int total = VestNumOpciones(ui);
    g_vest.fila = std::clamp(g_vest.fila, 0, std::max(0, total - 1));
    VestAsegurarScroll(total, kVestFilas, g_vest.scroll, g_vest.fila);
    v2::Texto(dl, q, kVestX0 + 32, kVestY0 + 36, v2::kLetraPeque, VestZonaLabel(ui), 0, 2, false, false, 380);
    const std::string der = Num(g_vest.fila + 1) + "/" + Num(total);
    v2::Texto(dl, q, kVestX1 - 32, kVestY0 + 36, v2::kLetraPeque, der, 2, 0, false, true, 220);
    for (int i = g_vest.scroll; i < total && i < g_vest.scroll + kVestFilas; ++i) {
      const float y = kVestFila0 + kVestPaso * float(i - g_vest.scroll);
      const bool sel = i == g_vest.fila;
      if (sel) v2::Franja(dl, q, kVestX0 + 18, y - 26, kVestX1 - 18, y + 26, t);
      v2::Etiqueta(dl, q, kVestX0 + 38, y, v2::kLetraFila - 2, VestEtiquetaOpcion(ui, i), sel, kVestX1 - kVestX0 - 76);
    }
    return;
  }
  if (g_vest.vista == 2) {
    const int ui = g_vest.zona;
    const int nc = VestNumCanales(ui);
    g_vest.canal_fila = std::clamp(g_vest.canal_fila, 0, nc + 3);
    g_vest.canal_sel = std::clamp(g_vest.canal_sel, 0, nc - 1);
    const std::string cab = VestValorZona(ui);
    v2::Texto(dl, q, kVestX0 + 32, kVestY0 + 36, v2::kLetraPeque, cab, 0, 2, false, false, 430);
    const std::string der = std::string(T::T("Forma", "Form")) + ": " + VestFormaLabel(g_vest.forma);
    v2::Texto(dl, q, kVestX1 - 32, kVestY0 + 36, v2::kLetraPeque, der, 2, 0, false, true, 280);
    for (int i = 0; i < nc; ++i) {
      const float y = 242 + 46 * float(i);
      const bool sel = g_vest.canal_fila == i || (g_vest.canal_fila >= nc && g_vest.canal_sel == i);
      if (g_vest.canal_fila == i) v2::Franja(dl, q, kVestX0 + 18, y - 22, kVestX1 - 18, y + 22, t);
      v2::Etiqueta(dl, q, kVestX0 + 38, y, v2::kLetraFila - 2, VestCanalLabel(ui, i), sel, 420);
      const ImU32 fab = VestCanalFabrica(ui, i);
      if (fab) v2::Orbe(dl, q, kVestX1 - 126, y, 13, fab);
      v2::Orbe(dl, q, kVestX1 - 68, y, 20, ColorHsv(VestColor(ui, i, g_vest.forma)));
    }
    const C::Hsv cur = VestColor(ui, g_vest.canal_sel, g_vest.forma);
    const char* nom[3] = {T::T("Tono", "Hue"), T::T("Saturación", "Saturation"), T::T("Brillo", "Brightness")};
    const int val[3] = {cur.h, cur.s, cur.v};
    for (int k = 0; k < 3; ++k) {
      const float y = 458 + 58 * float(k);
      if (g_vest.canal_fila == nc + k) v2::Franja(dl, q, kVestX0 + 18, y - 28, kVestX1 - 18, y + 24, t);
      v2::Etiqueta(dl, q, kVestX0 + 44, y, v2::kLetraFila - 2, nom[k], g_vest.canal_fila == nc + k, 230);
      BarraV2(dl, q, kVestX0 + 292, y, kVestX0 + 626, k, cur);
      v2::Texto(dl, q, kVestX1 - 54, y, v2::kLetraFila - 2, Num(val[k]), 2, 0, false, false, 110);
    }
    const bool rap = g_vest.canal_fila == nc + 3;
    const float qy = 650, oy = 706;
    if (rap) v2::Franja(dl, q, kVestX0 + 18, qy - 24, kVestX1 - 18, oy + 28, t);
    v2::Etiqueta(dl, q, kVestX0 + 38, qy, v2::kLetraPeque, T::T("Colores rápidos", "Quick colors"), rap, 360);
    const float ox0 = kVestX0 + 58, ox1 = kVestX1 - 58;
    for (int i = 0; i < kNumRapidosV2; ++i) {
      const float x = ox0 + (ox1 - ox0) * float(i) / float(std::max(1, kNumRapidosV2 - 1));
      if (rap && i == g_vest.rapido) dl->AddCircle(q.At(x, oy), 25 * q.s, IM_COL32(196, 238, 252, 255), 32, 3.5f * q.s);
      v2::Orbe(dl, q, x, oy, 18, ColorHsv(kRapidosV2[i]));
    }
    return;
  }
  const int total = 1 + int(g_vest.conjuntos.size());
  g_vest.fila = std::clamp(g_vest.fila, 0, total - 1);
  VestAsegurarScroll(total, kVestFilas, g_vest.scroll_conj, g_vest.fila);
  v2::Texto(dl, q, kVestX0 + 32, kVestY0 + 36, v2::kLetraPeque, T::T("Conjuntos", "Costumes"), 0, 2, false, false, 400);
  v2::Texto(dl, q, kVestX1 - 32, kVestY0 + 36, v2::kLetraPeque, Num(g_vest.fila + 1) + "/" + Num(total), 2, 0, false, true, 200);
  for (int i = g_vest.scroll_conj; i < total && i < g_vest.scroll_conj + kVestFilas; ++i) {
    const float y = kVestFila0 + kVestPaso * float(i - g_vest.scroll_conj);
    const bool sel = i == g_vest.fila;
    if (sel) v2::Franja(dl, q, kVestX0 + 18, y - 26, kVestX1 - 18, y + 26, t);
    std::string lab;
    if (i == 0) lab = std::string("+ ") + T::T("Guardar conjunto actual", "Save current outfit");
    else lab = VestNombre(g_vest.conjuntos[size_t(i - 1)].nombre);
    v2::Etiqueta(dl, q, kVestX0 + 38, y, v2::kLetraFila - 2, lab, sel, kVestX1 - kVestX0 - 76);
  }
}
void VestDibujarNombre(ImDrawList* dl, const S::Area& q, float t) {
  v2::Panel(dl, q, kVestX0, kVestY0, kVestX1, kVestY1);
  const char* tit = g_vest.nombre_accion == 0 ? T::T("Guardar conjunto", "Save outfit") : T::T("Cambiar nombre", "Rename outfit");
  v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 46, v2::kLetraFila, tit, 1, 2, false, false, kVestX1 - kVestX0 - 60);
  const std::string cursor = std::fmod(t, 1.0f) < 0.5f ? "_" : " ";
  v2::Caja(dl, q, kVestX0 + 40, kVestY0 + 76, kVestX1 - 40, kVestY0 + 122);
  v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 99, v2::kLetraFila, g_vest.nombre_txt + cursor, 1, 0, true, false,
            kVestX1 - kVestX0 - 90);
  const auto& v = LetrasNombre();
  constexpr int kCols = 10;
  const int filas = std::max(1, (int(v.size()) + kCols - 1) / kCols);
  const float gy0 = kVestY0 + 142, gy1 = kVestY1 - 22;
  const float cw = (kVestX1 - kVestX0 - 60) / float(kCols), ch = std::min(54.0f, (gy1 - gy0) / float(filas));
  for (int i = 0; i < int(v.size()); ++i) {
    const float x = kVestX0 + 30 + cw * float(i % kCols), y = gy0 + ch * float(i / kCols);
    const bool sel = i == g_vest.nombre_cur;
    if (sel) v2::Franja(dl, q, x + 2, y + 2, x + cw - 2, y + ch - 2, t);
    v2::Texto(dl, q, x + cw * 0.5f, y + ch * 0.5f, v2::kLetraFila - 2, v[size_t(i)], 1, sel ? 2 : 0, sel, !sel, cw - 8);
  }
}
void VestDibujarBorrar(ImDrawList* dl, const S::Area& q) {
  v2::Panel(dl, q, kVestX0, kVestY0, kVestX1, kVestY1);
  v2::Caja(dl, q, kVestX0 + 60, kVestY0 + 170, kVestX1 - 60, kVestY0 + 400);
  if (g_vest.salir_abierto) {
    v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 285, v2::kLetraFila, T::T("¿Guardar los cambios?", "Save the changes?"), 1, 2,
              false, false, kVestX1 - kVestX0 - 160);
    return;
  }
  v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 220, v2::kLetraFila, T::T("¿Borrar este conjunto?", "Delete this outfit?"), 1, 2,
            false, false, kVestX1 - kVestX0 - 160);
  v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 278, v2::kLetraFila, g_vest.borrar_nombre, 1, 0, false, false,
            kVestX1 - kVestX0 - 160);
  v2::Texto(dl, q, (kVestX0 + kVestX1) * 0.5f, kVestY0 + 350, v2::kLetraPeque, T::T("No se puede deshacer.", "This cannot be undone."), 1, 1,
            false, true, kVestX1 - kVestX0 - 160);
}
void VestExplicacion(ImDrawList* dl, const S::Area& q, const std::string& texto) {
  const float x0 = kVestX0, x1 = kVestX1, y0 = 766, ancho = (x1 - x0 - 48) * q.s, px = v2::kLetraMin * q.s;
  std::vector<std::string> lineas(1);
  size_t i = 0;
  while (i < texto.size()) {
    const size_t fin = std::min(texto.find(' ', i + 1), texto.size());
    const std::string palabra = texto.substr(i, fin - i);
    if (!lineas.back().empty() && v2::Ancho(px, lineas.back() + palabra) > ancho) {
      lineas.push_back(palabra[0] == ' ' ? palabra.substr(1) : palabra);
    } else {
      lineas.back() += palabra;
    }
    i = fin;
  }
  if (lineas.size() > 2) {   // no deberia: encoge la letra lo justo para que quepa en dos
    lineas.assign(1, {});
    float tam = v2::kLetraMin;
    for (;;) {
      lineas.assign(1, {});
      for (size_t k = 0; k < texto.size();) {
        const size_t fin = std::min(texto.find(' ', k + 1), texto.size());
        const std::string palabra = texto.substr(k, fin - k);
        if (!lineas.back().empty() && v2::Ancho(tam * q.s, lineas.back() + palabra) > ancho) {
          lineas.push_back(palabra[0] == ' ' ? palabra.substr(1) : palabra);
        } else {
          lineas.back() += palabra;
        }
        k = fin;
      }
      if (lineas.size() <= 2 || tam <= 14.0f) break;
      tam = std::max(14.0f, tam - 2.0f);
    }
    while (lineas.size() > 2) lineas.pop_back();
  }
  const float y1 = y0 + 22 + 26 * float(lineas.size()) + 8;
  v2::Caja(dl, q, x0, y0, x1, y1);
  for (size_t k = 0; k < lineas.size(); ++k)
    v2::Texto(dl, q, x0 + 24, y0 + 22 + 26 * float(k), v2::kLetraMin, lineas[k], 0, 0, false, false, x1 - x0 - 48);
}

std::string VestTextoAyuda(double ahora, bool ocupado) {
  if (!g_vest.aviso.empty() && ahora - g_vest.aviso_t < 4.0) return g_vest.aviso;
  if (ocupado && ahora - g_vest.cambio_t > 1.0) return T::T("Actualizando la vista…", "Updating the preview…");
  if (g_vest.vista == 0)
    return T::T("Pulsa A para probar. Guarda los cambios con RB.", "Press A to try it on. Press RB to save changes.");
  if (g_vest.vista == 1)
    return T::T("Pulsa A para aceptar o B para recuperar el aspecto anterior.", "Press A to accept or B to restore your previous look.");
  if (g_vest.vista == 2) {
    const int nc = VestNumCanales(g_vest.zona);
    return g_vest.canal_fila == nc + 3 ? T::T("Elige una muestra con izquierda/derecha y pulsa A para ponerla.", "Choose a swatch with left/right and press A to apply it.")
                                   : T::T("Izquierda/derecha: cambiar el valor. X: color original.", "Left/right: change the value. X: original color.");
  }
  return T::T("A: pon el conjunto. En los tuyos, X: nombre; Y: borrar.", "A: wear the outfit. On yours, X: rename; Y: delete.");
}

void VestuarioUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  const S::Area q = v2::Lienzo(a);
  auto& v = g_vest;
  const float dt = std::clamp(float(ahora - v.t_ant), 0.0f, 0.1f);
  v.t_ant = ahora;
  GatillosV2();
  const int rx = g_rx_v2.load();
  float rot = std::abs(rx) > 8000 ? float(rx) / 32767.0f : 0.0f;
  if (rot == 0.0f) {   // teclado: flechas (palanca derecha) o Q / E
    if (ImGui::IsKeyDown(ImGuiKey_RightArrow) || ImGui::IsKeyDown(ImGuiKey_E)) rot += 1.0f;
    if (ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_Q)) rot -= 1.0f;
  }
  if (rot != 0.0f) {
    g_giro += 3.0f * rot * dt;
    g_vista_v2 = -1;
  }
  if (const char* e = std::getenv("DBZ3_TEST_HEROE_YAW")) g_giro = float(std::atof(e)) / 45.0f, g_vista_v2 = -1;
  if (const char* e = std::getenv("DBZ3_TEST_HEROE_ANIM")) g_anim_v2 = std::clamp(std::atoi(e), 0, 31);
  bool cerrar = false, guardar = true;
  if (v.borrar_abierto) {
    if (p & kA) {
      v.borrar_abierto = false;
      VestBorrarPropio(v.borrar_propio, v.borrar_nombre, ahora);
    } else if (p & kB) {
      v.borrar_abierto = false;
    }
  } else if (v.salir_abierto) {
    if (p & (kA | kB)) v.salir_abierto = false, cerrar = true, guardar = (p & kA) != 0;
  } else if (v.nombre_abierto) {
    const int n = int(LetrasNombre().size());
    if (p & kLeft) v.nombre_cur = (v.nombre_cur + n - 1) % n;
    if (p & kRight) v.nombre_cur = (v.nombre_cur + 1) % n;
    if (p & kUp) v.nombre_cur = (v.nombre_cur + n - (10 % n)) % n;
    if (p & kDown) v.nombre_cur = (v.nombre_cur + 10) % n;
    if (p & kA) {
      const std::string& l = LetrasNombre()[size_t(v.nombre_cur)];
      if (v.nombre_txt.size() + l.size() <= 24) v.nombre_txt += l;
    }
    if (p & kX) BorrarLetra(v.nombre_txt);
    if (p & kY) VestAceptarNombre(ahora);
    else if (p & kB) v.nombre_abierto = false;
  } else if (v.vista == 0) {
    const auto filas = VestFilasZonas();
    const int n = std::max(1, int(filas.size()));
    v.fila = std::clamp(v.fila, 0, n - 1);
    if (p & kUp) v.fila = (v.fila + n - 1) % n;
    if (p & kDown) v.fila = (v.fila + 1) % n;
    const int sel = filas[size_t(v.fila)];
    if (p & kA) {
      if (sel < 0) VestAbrirConjuntos(ahora);
      else VestAbrirZona(sel, ahora);
    } else if (p & kX) {
      if (sel >= 0) {
        v.vista_origen = 0;
        v.fila_origen = v.fila;
        VestAbrirColores(sel, ahora);
      }
    } else if (p & kY) {
      VestCiclarForma(1, ahora);
    } else if (p & kLb) {
      VestCiclarAnim(ahora);
    } else if (p & kRb) {
      cerrar = true;
      guardar = true;
    } else if (p & kB) {
      if (H::ArgsFicha(Ficha(), H::Cuerpo(), H::Traje(), true) != H::ArgsFicha(v.entrada, H::Cuerpo(), H::Traje(), true) ||
          Ficha().vestuario != v.entrada.vestuario) v.salir_abierto = true;
      else cerrar = true, guardar = false;
    }
  } else if (v.vista == 1) {
    const int ui = v.zona;
    const int total = VestNumOpciones(ui);
    const int antes = v.fila;
    v.fila = std::clamp(v.fila, 0, std::max(0, total - 1));
    if (p & kUp) v.fila = (v.fila + total - 1) % total;
    if (p & kDown) v.fila = (v.fila + 1) % total;
    VestAsegurarScroll(total, kVestFilas, v.scroll, v.fila);
    if (v.fila != antes) {
      VestAplicarOpcion(ui, v.fila);
      v.cambio_t = ahora;
      v.aviso.clear();
      REXLOG_INFO("dbz3 vestuario: {} -> {}", VestZonaLabel(ui).c_str(), VestEtiquetaOpcion(ui, v.fila).c_str());
    }
    if (p & kA) {
      v.aviso.clear();
      REXLOG_INFO("dbz3 vestuario: {} confirmado ({})", VestZonaLabel(ui).c_str(), VestEtiquetaOpcion(ui, v.fila).c_str());
      VestVolverAZonas(ui);
    } else if (p & kB) {
      auto& h = Ficha();
      h.vestuario = v.zona_antes;
      h.mod20 = v.modelo_antes;
      h.pelo_c1 = v.pelo_zona;
      h.ojos_c = v.ojos_zona;
      v.modelo.Preparar(Banco20(), h);
      v.aviso.clear();
      REXLOG_INFO("dbz3 vestuario: {} cancelado (vuelve lo de antes)", VestZonaLabel(ui).c_str());
      VestVolverAZonas(ui);
    } else if (p & kX) {
      v.vista_origen = 1;
      v.fila_origen = v.fila;
      VestAbrirColores(ui, ahora);
    } else if (p & kY) {
      VestCiclarForma(1, ahora);
    } else if (p & kLb) {
      VestCiclarAnim(ahora);
    } else if (p & kRb) {
      cerrar = true;
      guardar = true;
    }
  } else if (v.vista == 2) {
    const int ui = v.zona;
    const int nc = VestNumCanales(ui);
    if (p & kUp) {
      v.canal_fila = (v.canal_fila + nc + 3) % (nc + 4);
      if (v.canal_fila < nc) v.canal_sel = v.canal_fila;
    }
    if (p & kDown) {
      v.canal_fila = (v.canal_fila + 1) % (nc + 4);
      if (v.canal_fila < nc) v.canal_sel = v.canal_fila;
    }
    if (v.canal_fila == nc + 3) {
      if (p & kLeft) v.rapido = (v.rapido + kNumRapidosV2 - 1) % kNumRapidosV2;
      if (p & kRight) v.rapido = (v.rapido + 1) % kNumRapidosV2;
      if (p & kA) {
        VestPonerColor(ui, v.canal_sel, v.forma, kRapidosV2[v.rapido]);
        v.cambio_t = ahora;
        REXLOG_INFO("dbz3 vestuario: color rapido {} en {} canal {}", v.rapido, VestZonaLabel(ui).c_str(), v.canal_sel);
      }
    } else {
      if (p & (kLeft | kRight)) {
        const int d = ((p & kRight) ? 1 : 0) - ((p & kLeft) ? 1 : 0);
        C::Hsv c = VestColor(ui, v.canal_sel, v.forma);
        const int barra = std::max(0, v.canal_fila - nc);   // en la fila del canal, el tono
        if (barra == 0) c.h = ((c.h + 10 * d) % 360 + 360) % 360;
        else if (barra == 1) c.s = std::clamp(c.s + 10 * d, -100, 100);
        else c.v = std::clamp(c.v + 10 * d, -100, 100);
        VestPonerColor(ui, v.canal_sel, v.forma, c);
        v.cambio_t = ahora;
      }
      if (p & kA) {
        v.aviso.clear();
        REXLOG_INFO("dbz3 vestuario: color confirmado en {} (forma {})", VestZonaLabel(ui).c_str(), v.forma);
        v.vista = v.vista_origen;
        v.fila = v.fila_origen;
      }
    }
    if (p & kX) {
      VestPonerColor(ui, v.canal_sel, v.forma, C::Hsv{});
      v.cambio_t = ahora;
      REXLOG_INFO("dbz3 vestuario: color original en {} canal {}", VestZonaLabel(ui).c_str(), v.canal_sel);
    }
    if (p & kY) VestCiclarForma(1, ahora);
    if (p & kLb) VestCiclarAnim(ahora);
    if (v.vista == 2 && (p & kB)) {
      auto& h = Ficha();
      h.vestuario = v.color_antes;
      h.pelo_c1 = v.pelo_c1_antes;
      h.pelo_c2 = v.pelo_c2_antes;
      h.ojos_c = v.ojos_antes;
      h.piel_c = v.piel_antes;
      v.aviso.clear();
      v.vista = v.vista_origen;
      v.fila = v.fila_origen;
    } else if (v.vista == 2 && (p & kRb)) {
      cerrar = true;
      guardar = true;
    }
  } else if (v.vista == 3) {
    const int total = 1 + int(v.conjuntos.size());
    v.fila = std::clamp(v.fila, 0, std::max(0, total - 1));
    if (p & kUp) v.fila = (v.fila + total - 1) % total;
    if (p & kDown) v.fila = (v.fila + 1) % total;
    VestAsegurarScroll(total, kVestFilas, v.scroll_conj, v.fila);
    const bool en_conjunto = v.fila > 0 && v.fila - 1 < int(v.conjuntos.size());
    const auto* conj = en_conjunto ? &v.conjuntos[size_t(v.fila - 1)] : nullptr;
    if (p & kA) {
      if (v.fila == 0) {
        if (Ficha().vestuario.empty()) VestAviso(T::T("Elige alguna pieza primero.", "Choose a piece first."), ahora);
        else VestAbrirNombre(0, -1, {}, ahora);
      } else if (conj) {
        Ficha().vestuario = dbz3::vestuario::Limpio(conj->vestuario);
        v.cambio_t = ahora;
        v.aviso.clear();
        REXLOG_INFO("dbz3 vestuario: conjunto '{}' puesto ({})", VestNombre(conj->nombre).c_str(), Ficha().vestuario.c_str());
      }
    } else if (p & kX) {
      if (conj && conj->propio) VestAbrirNombre(1, VestPropioIdx(v.fila), conj->nombre[0], ahora);
      else VestAviso(T::T("Los conjuntos del juego no se cambian de nombre.", "Game outfits cannot be renamed."), ahora);
    } else if (p & kY) {
      if (conj && conj->propio) {
        v.borrar_abierto = true;
        v.borrar_propio = VestPropioIdx(v.fila);
        v.borrar_nombre = VestNombre(conj->nombre);
      } else if (conj) {
        VestAviso(T::T("Los conjuntos del juego no se borran.", "Game outfits cannot be deleted."), ahora);
      }
    } else if (p & kLb) {
      VestCiclarAnim(ahora);
    } else if (p & kRb) {
      cerrar = true;
      guardar = true;
    } else if (p & kB) {
      v.vista = 0;
      v.fila = 0;
      v.scroll = 0;
    }
  }
  if (cerrar) {
    VestCerrar(guardar, ahora);
    if (!g_vest.abierto) return;
  }
  v2::Titulo(dl, q, T::T("Vestuario", "Wardrobe"));
  const bool ocupado = VestDibujarFigura(dl, q, ahora);
  if (v.borrar_abierto || v.salir_abierto) VestDibujarBorrar(dl, q);
  else if (v.nombre_abierto) VestDibujarNombre(dl, q, t);
  else VestDibujarPanel(dl, q, t);
  VestExplicacion(dl, q, VestTextoAyuda(ahora, ocupado));
  if (v.borrar_abierto || v.salir_abierto) v2::BarraAyuda(dl, q, {{"A", T::T("Sí", "Yes")}, {"B", T::T("No", "No")}}, 1585, 866);
  else if (v.nombre_abierto)
    v2::BarraAyuda(dl, q, {{"A", T::T("Escribir", "Type")}, {"X", T::T("Borrar", "Delete")}, {"Y", T::T("Aceptar", "OK")}, {"B", T::T("Cancelar", "Cancel")}}, 1585, 866);
  else if (v.vista == 0 || v.vista == 1) {
    int ui = v.zona;
    if (v.vista == 0) {
      const auto filas = VestFilasZonas();
      ui = filas[size_t(v.fila)];
    }
    std::vector<std::pair<const char*, const char*>> ayuda{{"A", T::T("Aceptar", "OK")}};
    if (VestZonaTienePieza(ui)) ayuda.emplace_back("X", T::T("Colores", "Colors"));
    ayuda.emplace_back("Y", T::T("Forma", "Form"));
    ayuda.emplace_back("LB", T::T("Animación", "Animation"));
    if (v.vista == 0) ayuda.emplace_back("RB", T::T("Guardar", "Save"));
    ayuda.emplace_back("B", T::T("Atrás", "Back"));
    v2::BarraAyuda(dl, q, ayuda, 1585, 866);
  }
  else if (v.vista == 2)
    v2::BarraAyuda(dl, q, {{"A", T::T("Aceptar", "OK")}, {"X", T::T("Original", "Original")}, {"Y", T::T("Forma", "Form")}, {"LB", T::T("Animación", "Animation")}, {"B", T::T("Atrás", "Back")}}, 1585, 866);
  else
    v2::BarraAyuda(dl, q, {{"A", T::T("Aceptar", "OK")}, {"X", T::T("Nombre", "Name")}, {"Y", T::T("Borrar", "Delete")}, {"B", T::T("Atrás", "Back")}}, 1585, 866);
  if (v.giro_forma_pendiente && !ocupado)
    VestCiclarForma(v.giro_forma_pendiente, ahora, true);
}

void PruebateloUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (g_vest.abierto) { VestuarioUI(dl, a, t, p); return; }
  const int n = int(g_pt.ids.size());
  if (p & kB) return CerrarPt(false);
  if (p & kA) return CerrarPt(true);
  const int antes = g_pt.sel, traje_antes = g_pt.traje, paleta_antes = g_pt.paleta;
  if (Editor100()) g_pt.sel = Z::Mover(antes, n, kColsPt, 0, !!(p&kDown) - !!(p&kUp));
  else {
    if (p & kUp) g_pt.sel = (g_pt.sel - kColsPt + n * kColsPt) % n;
    if (p & kDown) g_pt.sel = (g_pt.sel + kColsPt) % n;
  }
  if (p & kLb) g_pt.sel = (g_pt.sel + n - 1) % n;
  if (p & kRb) g_pt.sel = (g_pt.sel + 1) % n;
  const S::Area q = v2::Lienzo(a);
  constexpr float x0 = v2::kPanX0, x1 = v2::kPanX1, y0 = v2::kPanY0 + 20;
  constexpr float celda = 132, lado = 112, gx = x0 + (x1 - x0 - kColsPt * celda) * .5f, gy = y0 + 84;
  constexpr float px = x0 + 35, paso = (x1 - x0 - 70) / kNumPaletasPt, py = gy + celda * 3 + 86;
  const int inicio = g_pt.sel / 18 * 18, fin = std::min(n, inicio + 18);
  if (ImGui::IsMouseClicked(0)) {
    for (int i = 0; i < kNumPaletasPt; ++i) {
      const float x = px + paso * i;
      if (ImGui::IsMouseHoveringRect(q.At(x,py-26), q.At(x+paso,py+26), false)) {
        g_pt.paleta = i;
        dbz3::hub::QueueSe(2);
      }
    }
    if (Editor100()) for (int i = inicio; i < fin; ++i) {
      const float cx = gx + (i % kColsPt + .5f) * celda, cy = gy + ((i-inicio) / kColsPt + .5f) * celda;
      if (!ImGui::IsMouseHoveringRect(q.At(cx-60,cy-60),q.At(cx+60,cy+60),false)) continue;
      if (i == g_pt.sel) { dbz3::hub::QueueSe(3); return CerrarPt(true); }
      dbz3::hub::QueueSe(2); g_pt.sel = i;
    }
  }
  if (g_pt.sel != antes) g_pt.traje = g_pt.ids[g_pt.sel] == g_pt.cuerpo0 ? g_pt.traje0 : 0;
  const int nt = H::TrajesDeId(g_pt.ids[size_t(g_pt.sel)]);
  const bool fijo = g_pt.plantilla_inicial && g_pt.sel == 0;
  if (!fijo && (p & kLeft)) g_pt.traje = (g_pt.traje + nt - 1) % nt;
  if (!fijo && (p & kRight)) g_pt.traje = (g_pt.traje + 1) % nt;
  const int id = g_pt.ids[g_pt.sel], conjunto_antes = g_pt.conjunto;
  const bool cambio = g_pt.sel != antes || g_pt.traje != traje_antes;
  if (cambio) g_pt.conjunto = 0;
  const bool armario = !fijo && (id != g_pt.cuerpo0 || g_pt.traje != g_pt.traje0 || Ficha().cac100.empty()) &&
                       SiguientePt(id, g_pt.traje, 0) != 0;
  if (armario && ((p & kBackV2) || (ImGui::IsMouseClicked(0) &&
      ImGui::IsMouseHoveringRect(q.At(px,py+37),q.At(px+414,py+94),false))))
    g_pt.conjunto = SiguientePt(id, g_pt.traje, g_pt.conjunto);
  if (p & kStartV2) g_pt.paleta = g_pt.paleta ? 0 : g_pt.ultima;
  else g_pt.paleta = (g_pt.paleta + kNumPaletasPt + !!(p & kY) - !!(p & kX)) % kNumPaletasPt;
  if (cambio || g_pt.conjunto != conjunto_antes || g_pt.paleta != paleta_antes) VestirPt();

  v2::Titulo(dl, q, T::T("Pruébatelo", "Try it on"));
  std::swap(g_pt.vista, Ficha());
  Z::Restaurar(g_pt.sesion_vista);
  FiguraV2(dl, q);
  const ImU32 originales[] = {ColorOriginalParte(0), ColorOriginalParte(1), ColorOriginalParte(2), ColorOriginalParte(3)};
  Z::Restaurar(g_pt.inicio);
  std::swap(g_pt.vista, Ficha());
  v2::Panel(dl, q, x0, y0, x1, py + 112);
  v2::Texto(dl, q, x0 + 40, y0 + 50, v2::kLetraTitulo, M::Nombre(id), 0, 2, false, false, 530);
  v2::Texto(dl, q, x1 - 40, y0 + 50, v2::kLetraFila,
            fijo ? T::T("Plantilla actual", "Current template") :
            T::T("Traje ", "Costume ") + Num(g_pt.traje + 1) + "/" + Num(nt), 2, 0, false, false, 320);
  for (int i = inicio; i < fin; ++i) {
    const float cx = gx + (i % kColsPt) * celda + celda * 0.5f, cy = gy + ((i-inicio) / kColsPt) * celda + celda * 0.5f;
    const bool sel = i == g_pt.sel;
    if (sel) v2::Franja(dl, q, cx - celda * 0.5f + 2, cy - celda * 0.5f + 2, cx + celda * 0.5f - 2, cy + celda * 0.5f - 2, t);
    Cara(dl, q, g_pt.ids[size_t(i)], cx, cy, lado, sel ? 255 : 150);
    if (sel)
      dl->AddRect(q.At(cx - celda * 0.5f + 2, cy - celda * 0.5f + 2), q.At(cx + celda * 0.5f - 2, cy + celda * 0.5f - 2),
                  IM_COL32(255, 200, 60, 255), 8 * q.s, 0, 4 * q.s);
  }
  const auto& paleta = kPaletasPt[g_pt.paleta];
  v2::Texto(dl, q, px, py-51, v2::kLetraFila, T::T(paleta.es, paleta.en), 0, 2, false, false, 420);
  if (g_pt.ultima)
    v2::Texto(dl, q, x1-35, py-51, v2::kLetraPeque, g_pt.paleta ?
              T::T("START · Ver mis colores", "START · View my colors") :
              T::T("START · Volver a la paleta", "START · Back to palette"), 2, 1, false, false, 440);
  for (int i = 0; i < kNumPaletasPt; ++i) {
    const float x = px + i * paso;
    if (i == g_pt.paleta) v2::Franja(dl, q, x, py-26, x+paso, py+26, t);
    else v2::Caja(dl, q, x+3, py-23, x+paso-3, py+23);
    for (int j = 0; j < 4; ++j) {
      const auto& c = i ? kPaletasPt[i].zonas[j] : Ficha().parte[j];
      const auto color = originales[j] && !c.h && !c.s && !c.v ? originales[j] : ColorHsv(c);
      v2::Orbe(dl, q, x+paso*.5f+(j-1.5f)*23, py, 9, color);
    }
  }
  if (armario)
    v2::Texto(dl, q, px, py+65, v2::kLetraPeque, std::string(T::T("(BACK) ", "(BACK) ")) + NombrePt(id, g_pt.conjunto), 0, 2, false, false, 414);
  v2::Texto(dl, q, px+(armario ? 426 : 0), py+65, v2::kLetraPeque, id != g_pt.cuerpo0 && !g_pt.inicio.abierto ?
            T::T("Cambiar de cuerpo puede gastar un deseo.", "Changing body may cost a wish.") :
            armario ? T::T("Ajusta las piezas al volver.", "Edit parts when you return.") :
            T::T("Puedes ajustar cada tono en el editor.", "Fine-tune each color in the editor."), 0, 1, false, false, x1-x0-70-(armario ? 426 : 0));
  v2::BarraAyuda(dl, q, {{"LB",""}, {"RB",T::T("Guerrero","Warrior")}, {"PAD",T::T("Traje","Costume")},
                         {"X",""}, {"Y",T::T("Paleta","Palette")}, {"A",T::T("Usar","Apply")}, {"B",T::T("Cancelar","Cancel")}});
}

void ModoFotoUI(ImDrawList* dl, const S::Area& a, uint16_t p, double ahora) {
  if (p & kB) {
    g_cac12 = 0;
    REXLOG_INFO("dbz3 heroe: CAC-12: modo foto cerrado");
    return;
  }
  if (p & (kLeft | kRight)) g_giro += (p & kRight) ? 1.0f : -1.0f, g_vista_v2 = -1;
  if (p & (kUp | kDown)) {
    g_cam_zoom = std::clamp(g_cam_zoom * ((p & kUp) ? 1.15f : 1.0f / 1.15f), 0.62f, 3.20f);
    REXLOG_INFO("dbz3 heroe: CAC-12: modo foto zoom {:.2f}", g_cam_zoom);
  }
  if (p) g_foto_t0 = ahora;
  S::Area q = v2::Lienzo(a);
  const float dx = (800 - v2::kFigCx) * q.s;   // el personaje al centro
  q.p0.x += dx, q.p1.x += dx;
  FiguraV2(dl, q);
  if (ahora - g_foto_t0 < 3.0)   // la ayuda se va a los 3 s: la foto sale limpia
    v2::BarraAyuda(dl, v2::Lienzo(a), {{"PAD", T::T("Girar y acercar", "Turn and zoom")}, {"LT", ""}, {"RT", T::T("Vistas", "Views")},
                                       {"B", T::T("Salir", "Exit")}});
}
bool VestuarioPropio() {
  // Se consulta al dibujar la ayuda. La comprobación de los archivos se hace solo al entrar.
  return Activo20() && Ficha().cac100.empty() && dbz3::vestuario::Disponible(H::Cuerpo()) && Banco20().Admite(Ficha().mod20);
}
}  // namespace

void AbrirPruebatelo() {
  if (VestuarioPropio()) {
    if (!MO::Vigente(H::Cuerpo(), H::Traje(), Ficha())) {
      g_z.aviso = AvisoBanco20(T::T("Falta el proveedor. Combate sin preparar.", "Missing provider. Battle model not built."));
      return;
    }
    AbrirVestuario();
    return;
  }
  g_pt = {};
  g_pt.ids = H::CuerposNativos();
  g_pt.cuerpo0 = H::Cuerpo();
  g_pt.traje0 = g_pt.traje = H::Traje();
  g_pt.inicio = Z::Capturar();
  const auto it = std::find(g_pt.ids.begin(), g_pt.ids.end(), g_pt.cuerpo0);
  g_pt.plantilla_inicial = it == g_pt.ids.end();
  // El cuerpo de una plantilla no se ofrece como donante libre. Sólo conservar su traje actual.
  if (g_pt.plantilla_inicial) g_pt.ids.insert(g_pt.ids.begin(), g_pt.cuerpo0);
  else g_pt.sel = int(it - g_pt.ids.begin());
  g_cac12 = H::CuerpoPropio(g_pt.cuerpo0) ? 0 : 1;
  if (g_cac12) {
    g_azar_candidato.reset();
    g_pt.vista = Ficha();
    g_pt.sesion_vista = g_pt.inicio;
  }
  REXLOG_INFO("dbz3 heroe: CAC-12: pruebatelo abierto ({} cuerpos, cursor en {})", g_pt.ids.size(), g_pt.cuerpo0);
}
void AbrirModoFoto() {
  g_cac12 = 2;
  g_foto_t0 = dbz3::RelojT(ImGui::GetTime());
  REXLOG_INFO("dbz3 heroe: CAC-12: modo foto");
}
