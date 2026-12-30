// dbz3 - Modo Heroe: puntos de interes en el vuelo de Dragon Universe (dbz3_heroe_puntos). Solo se incluye en
// campaigns.cpp. Todo sale de res/heroe/puntos.toml: las marcas son las del juego (crear 821C2778, quitar 821C2828) y los combates
// son los opcionales nativos (2400-2404: vuelven solos al mapa), con el rival, el sitio y las reglas puestos justo antes de cargar.
// Nuestras marcas se distinguen por el radio (+12) acabado en ,25: con el ajuste apagado se retiran del guardado y no queda rastro.
#include "heroe_puntos.h"
#include "roster_ext.h"

REXCVAR_DEFINE_BOOL(dbz3_heroe_puntos, true, "DBZ3/Mods",
                    "Hero Mode (BETA): optional points of interest on the Dragon Universe map (rivals, trials, races, shops, secrets)");
DBZ3_EXTERN_EU(dbz3eu_sub_821C1968);

namespace dbz3::rpg {   // rpg.cpp
dbz3::heroe::puntos::Vista PuntosVer();
std::vector<std::string> GanadoHeroe(bool premios);
bool PuntoGuardar(int n, int estado, const dbz3::heroe::puntos::Premio& p, int precio, int rival, int forma);
}
namespace dbz3::heroe::puntos {   // heroe_puntos_premio.inl
bool Cumple(int tipo, int valor);
std::string TextoObjetivo(int tipo, int valor);
std::string NombreDesbloqueo(const std::string& id);
}
namespace dbz3::modos { std::string Nombre(int id); }
namespace dbz3::heroe { std::string RivalDelTramo(int tramo, int k); }   // heroe.cpp

namespace dbz3::heroe::puntos {
static size_t Idioma() {
  for (size_t i = 0; i < 7; ++i)
    if (!std::strcmp(dbz3::i18n::LangCode(), kIdiomas[i])) return i;
  return 1;
}
static const std::string& De(const Textos& t) { const std::string& s = t[Idioma()]; return s.empty() ? t[1] : s; }

static Pos LeerPos(const toml::node_view<const toml::node>& v) {
  Pos p{};
  if (const toml::array* a = v.as_array())
    for (size_t i = 0; i < 3 && i < a->size(); ++i) p[i] = std::clamp(float((*a)[i].value_or(0.0)), -7999.0f, 7999.0f);
  return p;
}
static Premio LeerPremio(const toml::node_view<const toml::node>& v) {
  Premio p;
  p.zenie = std::clamp(int(v["zenie"].value_or(int64_t(0))), 0, 100000);
  p.ph = std::clamp(int(v["ph"].value_or(int64_t(0))), 0, 50);
  p.exp = std::clamp(int(v["exp"].value_or(int64_t(0))), 0, 50);
  p.maestro = int(v["maestro"].value_or(int64_t(-1)));
  p.entreno = std::clamp(int(v["entreno"].value_or(int64_t(0))), 0, 100);
  p.desbloqueo = v["desbloqueo"].value_or(std::string());
  if (p.desbloqueo.size() >= 48) p.desbloqueo.clear();   // no cabe en la ficha
  return p;
}
static int Indice(const std::string& s, const char* const* lista, int n) {
  for (int i = 0; i < n; ++i)
    if (s == lista[i]) return i;
  return -1;
}
static bool LeerPunto(const toml::table& t, Punto& p) {
  auto num = [](const toml::node_view<const toml::node>& v, int d) { return int(v.value_or(int64_t(d))); };
  const auto v = toml::node_view<const toml::node>(t);
  p.n = num(v["n"], 0), p.id = v["id"].value_or(std::string()), p.tipo = Indice(v["tipo"].value_or(std::string()), kTipos, 9);
  p.planeta = num(v["planeta"], 0), p.nivel = num(v["nivel"], 0), p.zona = num(v["zona"], 0), p.icono = num(v["icono"], 0);
  p.segundos = std::clamp(num(v["segundos"], 60), 5, 600), p.pos = LeerPos(v["pos"]), p.premio = LeerPremio(v["premio"]);
  if (p.n < 1 || p.n > kMax || p.tipo < 0 || p.id.empty()) return false;
  if (const toml::array* a = v["tramos"].as_array()) for (const auto& e : *a) p.tramos.push_back(int(e.value_or(int64_t(-1))));
  if (const toml::array* a = v["tras"].as_array()) for (const auto& e : *a) p.tras.push_back(e.value_or(std::string()));
  if (const toml::array* a = v["ruta"].as_array()) for (const auto& e : *a) p.ruta.push_back(LeerPos(toml::node_view<const toml::node>(e)));
  if (const toml::array* a = v["venta"].as_array())
    for (const auto& e : *a) {
      const auto o = toml::node_view<const toml::node>(e);
      p.venta.push_back({o["desbloqueo"].value_or(std::string()), std::clamp(num(o["ph"], 0), 0, 50), std::max(0, num(o["precio"], 0))});
    }
  for (size_t i = 0; i < 7; ++i) p.nombre[i] = v["nombre"][kIdiomas[i]].value_or(std::string()), p.texto[i] = v["texto"][kIdiomas[i]].value_or(std::string());
  if (const toml::array* a = v["combate"].as_array())
    for (const auto& e : *a) {
      const auto o = toml::node_view<const toml::node>(e);
      Combate c;
      if (const auto s = o["rival"].value<std::string>()) c.rival = dbz3::roster::IdPorNombre(*s);
      else c.rival = num(o["rival"], -1);
      if (c.rival < 0) { REXLOG_INFO("dbz3 puntos: {} sin su rival en el elenco: no sale", p.id); return false; }
      c.forma = num(o["forma"], 0), c.traje = num(o["traje"], 0), c.escenario = num(o["escenario"], 0);
      c.nivel = std::clamp(num(o["nivel"], 1), 1, 99), c.exp = num(o["exp"], 0), c.condicion = num(o["condicion"], 0);
      c.tiempo = num(o["tiempo"], 0), c.nivel_heroe = num(o["nivel_heroe"], 0);
      if (o["pos"].is_array()) c.movido = true, c.pos = LeerPos(o["pos"]);
      static constexpr const char* kObj[] = {"victorias", "vida", "tiempo", "combo", "tecnicas", "sin_tecnicas", "contras", "agarres", "remontada"};
      c.objetivo = Indice(o["objetivo"]["tipo"].value_or(std::string()), kObj, 9), c.valor = num(o["objetivo"]["valor"], 0);
      c.premio = LeerPremio(o["premio"]);
      p.combates.push_back(std::move(c));
    }
  const bool pelea = p.tipo == kRival || p.tipo == kMaestro || p.tipo == kJefe || p.tipo == kDefensa;
  return !(pelea && p.combates.empty()) && !(p.tipo == kTienda && p.venta.empty()) && !(p.tipo == kCarrera && p.ruta.empty()) &&
         !(p.tipo == kPersecucion && p.ruta.size() < 2) && !(p.tipo == kDefensa && p.ruta.size() < p.combates.size()) && p.Pasos() <= 14;
}
static const std::vector<Punto>& Tabla() {
  static const std::vector<Punto> v = [] {
    std::vector<Punto> out;
    std::error_code ec;
    std::filesystem::path f = dbz3::settings::UserDataRoot() / "heroe" / "puntos.toml";
    if (!std::filesystem::exists(f, ec)) f = dbz3::ModsRoot().parent_path() / "res" / "heroe" / "puntos.toml";
    std::vector<bool> usado(kMax + 1);
    size_t total = 0;
    try {
      const toml::table t = toml::parse_file(f.string());
      if (const toml::array* a = t["punto"].as_array())
        for (const auto& e : *a) {
          ++total;
          Punto p;
          if (e.as_table() && LeerPunto(*e.as_table(), p) && !usado[size_t(p.n)]) usado[size_t(p.n)] = true, out.push_back(std::move(p));
          else REXLOG_INFO("dbz3 puntos: entrada {} ({}) fuera", total, p.id);
        }
    } catch (const std::exception& e) { REXLOG_WARN("dbz3 puntos: {}: {}", f.string(), e.what()); }
    REXLOG_INFO("dbz3 puntos: {} de {} en {}", out.size(), total, f.string());
    return out;
  }();
  return v;
}
}  // namespace dbz3::heroe::puntos

namespace dbz3::campaigns {
namespace P = dbz3::heroe::puntos;
namespace {
// Escenas 2400-2404 con el cuerpo comun (dialogo, combate, vuelta al mapa) y rival generico: valor = (codigo - 2400) * 100 + entrada.
// Sin la entrada 0 de cada una (0 y 100): son los combates opcionales de la ruta (heroe_sagas_a_du.py) y conviven en el mapa.
constexpr uint16_t kEscenas[] = {1, 2, 10, 14, 15, 17, 18, 22, 23, 24, 25, 26, 27, 28, 30, 101, 102, 103, 104, 105, 106, 107,
                                 108, 112, 117, 123, 124, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142};
std::mutex g_placa_mu;
P::Placa g_placa;   // con g_placa_mu
struct {
  P::Vista v;
  std::array<bool, P::kMax + 1> visto{};   // descubiertos sin guardar (van a la ficha con el siguiente punto o combate)
  long long leido = -100000, ult = 0, lanzado = 0, aviso_hasta = 0;
  std::string aviso;
  std::vector<std::string> cola;     // avisos que esperan a que acabe el de ahora (lo ganado tras cada pelea)
  const P::Punto* pelea = nullptr;   // combate en curso
  int k = 0;
  bool cobrado = false;
  const P::Punto* reto = nullptr;    // carrera o defensa con el reloj en marcha
  int paso = 0, oferta = 0;
  float reloj = 0;
  struct Huida { float avance = 0, aliento = 1; bool cansado = false; };
  std::array<Huida, P::kMax + 1> huida{};   // persecuciones: segundos de ruta recorridos y fuerzas que le quedan
} g_pt;
// Persecucion: distancia a la que huye, velocidad al huir y cansado (1 = la de su ruta), segundos de aguante y de descanso.
constexpr float kHuyeDist = 3500, kHuyeRapido = 1.8f, kHuyeLento = 0.5f, kHuyeAguante = 6, kHuyeDescanso = 4;
struct MarcaPunto {
  uint32_t palabra;
  int icono, zona, k;
  float radio;
  P::Pos pos;
  const P::Punto* p;
  bool movil, hecha;
};
std::vector<MarcaPunto> g_marcas_pt;   // las del ultimo cuadro de mapa
const char* L7(const char* es, const char* en, const char* fr, const char* de, const char* it, const char* pt, const char* ja) {
  const char* const v[] = {es, en, fr, de, it, pt, ja};
  return v[P::Idioma()];
}
}  // namespace

bool LeerPlacaPunto(P::Placa& p) {
  std::lock_guard<std::mutex> lk(g_placa_mu);
  if (AhoraMs() - g_placa.ms > 250) return false;
  p = g_placa;
  return true;
}

static int EstadoPunto(int n) { return std::max<int>(g_pt.v.estado[size_t(n)], g_pt.visto[size_t(n)]); }
static bool PuntoHecho(const P::Punto& p) { return EstadoPunto(p.n) >= 1 + p.Pasos(); }
static void AvisoPunto(std::string s, int ms = 4500) { g_pt.aviso = std::move(s), g_pt.aviso_hasta = AhoraMs() + ms; }
static std::string TextoPh(int n) {
  return "+" + std::to_string(n) + " " + (n == 1 ? L7("punto de habilidad", "skill point", "point de compétence", "Fähigkeitspunkt", "punto abilità", "ponto de habilidade", "スキルポイント")
                                                 : L7("puntos de habilidad", "skill points", "points de compétence", "Fähigkeitspunkte", "punti abilità", "pontos de habilidade", "スキルポイント"));
}
static std::string TextoPremio(const P::Premio& p) {
  std::string s;
  auto mas = [&](const std::string& t) { s += (s.empty() ? "" : "  ") + t; };
  if (!p.desbloqueo.empty()) mas(P::NombreDesbloqueo(p.desbloqueo));
  if (p.zenie) mas(std::to_string(p.zenie) + " Zenie");
  if (p.ph) mas(TextoPh(p.ph));
  if (p.entreno) mas("+" + std::to_string(p.entreno) + " %");
  if (p.exp) mas("+" + std::to_string(p.exp) + " XP");
  return s;
}
static bool GuardarPunto(int n, int estado, const P::Premio& premio, int precio = 0, int rival = -1, int forma = -1) {
  const bool ok = dbz3::rpg::PuntoGuardar(n, estado, premio, precio, rival, forma);
  g_pt.leido = -100000;
  if (ok) g_pt.v.estado[size_t(n)] = uint8_t(estado);
  return ok;
}
// Los descubiertos se escriben al salir del mapa (ya hay una carga), nunca volando.
static void GuardarVistos() {
  for (int n = 1; n <= P::kMax; ++n)
    if (g_pt.visto[size_t(n)] && !g_pt.v.estado[size_t(n)] && GuardarPunto(n, 1, {})) g_pt.visto[size_t(n)] = false;
}
// Punto superado del todo o un paso mas: ficha, premio y aviso.
static void PasoPunto(const P::Punto& p, int k, const P::Premio& premio, int rival = -1, int forma = -1) {
  // El ultimo combate cobra tambien el premio del punto, en un solo guardado: PuntoGuardar no paga dos veces el mismo estado.
  P::Premio total = premio;
  if (const P::Premio& fin = p.premio; 2 + k >= 1 + p.Pasos() && !p.combates.empty()) {
    total.zenie += fin.zenie, total.ph += fin.ph, total.exp += fin.exp, total.entreno += fin.entreno;
    if (total.maestro < 0) total.maestro = fin.maestro;
    if (total.desbloqueo.empty()) total.desbloqueo = fin.desbloqueo;
  }
  if (!GuardarPunto(p.n, 2 + k, total, 0, rival, forma)) return;
  g_pt.cola = dbz3::rpg::GanadoHeroe(false);
  AvisoPunto(std::string(L7("¡Superado!", "Cleared!", "Réussi !", "Geschafft!", "Superato!", "Concluído!", "クリア！")) + "  " + TextoPremio(total), 6000);
}

// 8215E9C8: se lanza una escena desde el mapa.
static void PuntoLanzado(uint32_t palabra) {
  g_pt.pelea = nullptr;
  if (!REXCVAR_GET(dbz3_heroe_puntos)) return;
  for (const MarcaPunto& m : g_marcas_pt)
    if (m.palabra == palabra && m.radio > 1) g_pt.pelea = m.p, g_pt.k = m.k, g_pt.cobrado = false, g_pt.lanzado = AhoraMs();
  if (!g_pt.pelea && (palabra >> 16) != 3000) g_pt.reto = nullptr;   // otra escena: el reto con reloj se deja
  if (!g_marcas_pt.empty()) GuardarVistos();
  if (g_pt.pelea) REXLOG_INFO("dbz3 puntos: combate {} de {} (escena {}.{})", g_pt.k + 1, g_pt.pelea->id, palabra >> 16, palabra & 0xFFFF);
}
// modos.cpp, fin de cualquier combate que no es de otro modo.
void PuntoFinCombate(bool ganado) {
  if (!g_pt.pelea || g_pt.cobrado) return;
  const P::Punto& p = *g_pt.pelea;
  const P::Combate& c = p.combates[size_t(g_pt.k)];
  REXLOG_INFO("dbz3 puntos: fin del combate {} de {}: {}", g_pt.k + 1, p.id, ganado ? "ganado" : "perdido");
  if (!ganado) return;
  g_pt.cobrado = true;
  if (P::Cumple(c.objetivo, c.valor)) PasoPunto(p, g_pt.k, c.premio, c.rival, c.forma);
  else AvisoPunto(std::string(L7("Prueba sin superar: ", "Trial not cleared: ", "Épreuve échouée : ", "Prüfung nicht bestanden: ", "Prova non superata: ",
                                 "Prova não concluída: ", "試練失敗：")) + P::TextoObjetivo(c.objetivo, c.valor), 6000);
}

// 821C8268 US / 821C7050 EU. El mapa general mide 200 x 200 en el lienzo
// nativo 600 x 450, centrado en (484,319) con 100 de margen en 16:9.
// Usar la extensión del terreno real, sin proyectar con la cámara del radar.
static float EscalaMapaPuntos(uint8_t* base, uint32_t blk) {
  constexpr dbz3::GA mapa = 0x82479A60;
  if (REX_LOAD_U32(mapa + 224) != 1 || REX_LOAD_U32(mapa + 180) != blk ||
      REX_LOAD_U32(mapa + 216) == 8 || DuCover() || CruceEnMapa()) return 0.f;
  const uint32_t hud = REX_LOAD_U32(dbz3::GuestAddr(0x8247A8A0u, 0x8247A890u));
  const uint32_t terreno = REX_LOAD_U32(dbz3::GuestAddr(0x82479770u, 0x82479760u));
  // 821C8F58: +413=2 está listo, +414=0 dibuja el mapa. El radar tiene +414=1.
  if (!hud || !terreno || REX_LOAD_U8(hud + 413) != 2 || REX_LOAD_U8(hud + 414) != 0) return 0.f;
  const int sectores = REX_LOAD_U8(terreno + 6880);
  return sectores > 0 && sectores <= 16 ? 400.f / (4000.f * sectores) : 0.f;
}

static void TickPuntos(PPCContext& ctx, uint8_t* base, uint32_t slot) {
  const uint32_t blk = dbz3::GA(0x8247A9B0) + 128u + 4624u * slot, marks = blk + 128u;
  auto f = [&](uint32_t a) { return std::bit_cast<float>(REX_LOAD_U32(a)); };
  auto env = [](float d) { return d < -8000.f ? d + 16000.f : d > 8000.f ? d - 16000.f : d; };
  // Solo pruebas: DBZ3_TEST_PUNTO_IR = fichero con «x y z»; se lee una vez, coloca ahi al Heroe y se retira.
  if (static const char* ir = std::getenv("DBZ3_TEST_PUNTO_IR"); ir && ir[0]) {
    std::error_code ec;
    if (std::filesystem::exists(ir, ec)) {
      P::Pos v{};
      if (std::ifstream in(ir); in >> v[0] >> v[1] >> v[2]) {
        for (uint32_t j = 0; j < 3; ++j) REX_STORE_U32(blk + 4544 + 4 * j, std::bit_cast<uint32_t>(v[j]));
        if (uint32_t rumbo; in >> rumbo) REX_STORE_U32(blk + 4560, rumbo & 0xFFFF);   // cuarto dato, opcional: 0 = mira hacia -z
      }
      std::filesystem::remove(ir, ec);
    }
  }
  const float ax = f(blk + 4544), ay = f(blk + 4548), az = f(blk + 4552);
  auto dist = [&](const P::Pos& p) { const float x = env(p[0] - ax), y = p[1] - ay, z = env(p[2] - az); return std::sqrt(x * x + y * y + z * z); };
  auto plana = [&](const P::Pos& p) { return std::hypot(env(p[0] - ax), env(p[2] - az)); };
  const long long ahora = AhoraMs();
  const float dt = std::clamp(float(ahora - g_pt.ult) / 1000.f, 0.f, 0.1f);
  g_pt.ult = ahora;
  g_marcas_pt.clear();
  P::Placa placa;
  if (REXCVAR_GET(dbz3_heroe_puntos) && !P::Tabla().empty()) {
    if (static bool panel = false; !panel) panel = true, dbz3::modos::AsegurarPanel();
    if (ahora - g_pt.leido > 1000) g_pt.v = dbz3::rpg::PuntosVer(), g_pt.leido = ahora;
    if (g_pt.pelea && ahora - g_pt.lanzado > 3000) g_pt.pelea = nullptr;   // de vuelta en el mapa
    const uint32_t boton = dbz3::GA(0x8238B780) + REX_LOAD_U32(dbz3::GA(0x8238B670)) * 184 + 14;
    const uint16_t pulsado = REX_LOAD_U16(boton);
    const int tramo = dbz3::heroe::Tramo(), planeta = REX_LOAD_U8(blk + 4576);
    const float escala = EscalaMapaPuntos(base, blk);
    auto& mapa = placa.mapa;
    mapa.abierto = escala > 0;
    // Las marcas del vuelo se desplazan a la copia más cercana. El plano
    // utiliza siempre la copia central del planeta, incluso al cruzar el borde.
    const auto proyectar = [escala](float x, float z) {
      auto centro = [escala](float v) {
        v *= escala;
        return v - 400.f * std::floor((v + 200.f) / 400.f);
      };
      return std::array<float, 2>{1168.f + centro(x), 638.f + centro(z)};
    };
    struct { float d = 1e9f; P::Pos pos{}; std::string rival; } hist;   // marca de la historia mas cercana
    bool hist_cerca = false;
    std::vector<std::pair<uint32_t, std::string>> hist_rivales;
    {
      mapa.idioma = P::Idioma();
      if (mapa.abierto) mapa.nativos.push_back(proyectar(ax,az));
      const int a = dbz3::heroe::Rutas() ? dbz3::heroe::CaminoDelCruce(0) : -1;
      const int b = a>=0 ? dbz3::heroe::CaminoDelCruce(1) : -1;
      // Coincide con la elección de ruta mediante X/Y. La tabla puede tener
      // entradas de otra etapa y una batalla opcional además de los dos caminos.
      const uint32_t ruta_a = ((a>=0 && a<3 ? 5500u+uint32_t(a)*100u : 5400u)+slot)<<16;
      const uint32_t ruta_b = ((5400u+slot)<<16) | (1000u+2u*uint32_t(std::max(b,0)));
      for (uint32_t i=0; i<64; ++i) {
        const uint32_t m=marks+64*i;
        // El mapa de DU oculta las marcas de camino con 0x40/0x80.
        // Conservamos el rojo de la historia también en los cruces de ruta.
        const uint32_t w=SinReintento(REX_LOAD_U32(m));   // tras una derrota la marca vuelve con 0x8000
        if (!w || w==0xffffffffu) continue;
        const uint32_t code=w>>16, entry=w&0xffffu;
        const bool combate=code>=5400u && code<5800u && code%100u==slot;
        const bool camino=code==5400u+slot && entry>=1000u && entry<1200u;
        const bool historia=(a>=0 && b>=0) ? (w==ruta_a || w==ruta_b) :
                            combate && !(entry&1u) && (entry<1000u || camino);
        if (historia) {
          const P::Pos hp{f(m+16),f(m+20),f(m+24)};
          std::string rival = camino ? dbz3::heroe::RivalDelTramo(int(entry-1000u)/2, 0) : dbz3::heroe::RivalDelTramo(tramo, int(entry/2u));
          const float d=dist(hp);
          hist_cerca |= d<1100.f;
          if (d<hist.d) hist.d=d, hist.pos=hp, hist.rival=rival;
          hist_rivales.emplace_back(w,std::move(rival));
        }
        if (!mapa.abierto) continue;
        auto pos=proyectar(f(m+16),f(m+24));
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1])) continue;
        if (!(REX_LOAD_U32(m+4)&0xc0u)) {
          mapa.nativos.push_back(pos);
          mapa.historia_nativa |= historia;
        } else if (historia) {
          mapa.puntos.push_back({P::kSenalHistoria,pos[0],pos[1],false});
        }
      }
    }
    int total = 0, hechos = 0, orden = 0;
    const P::Punto* cerca = nullptr;   // el nuestro mas proximo de los que no son combate
    struct Proximo { float d; const P::Punto* p; P::Pos pos; };
    std::vector<Proximo> proximos;
    float cerca_d = 1000.f, ki = 1.f, presa_d = kHuyeDist;
    const P::Punto* presa = nullptr;   // la persecucion descubierta mas cercana
    P::Pos presa_pos{};
    bool en_lista = false;
    for (const P::Punto& p : P::Tabla()) {
      if (std::find(p.tramos.begin(), p.tramos.end(), tramo) == p.tramos.end()) continue;
      ++total, hechos += PuntoHecho(p);
      if (p.planeta != planeta) continue;
      const uint32_t w = kEscenas[size_t(orden++) % std::size(kEscenas)];
      const bool empezado = EstadoPunto(p.n) > 0;   // lo ya descubierto en una partida no se esconde
      if (PuntoHecho(p) || (!empezado && p.nivel > g_pt.v.nivel)) continue;
      if (!empezado && !std::all_of(p.tras.begin(), p.tras.end(), [](const std::string& id) {
            const auto& t = P::Tabla();
            const auto it = std::find_if(t.begin(), t.end(), [&](const P::Punto& x) { return x.id == id; });
            return it == t.end() || PuntoHecho(*it);
          })) continue;
      const bool en_reto = g_pt.reto == &p;
      en_lista |= en_reto;
      if (g_pt.reto && !en_reto) continue;   // con un reto en marcha solo se ve el suyo
      const int e = EstadoPunto(p.n), k = std::max(0, e - 1);
      const bool combate = !p.combates.empty() && (p.tipo != P::kDefensa || en_reto);
      if (combate && p.combates[size_t(k)].nivel_heroe > g_pt.v.nivel) continue;
      MarcaPunto m{((2400u + w / 100) << 16) | (w % 100), p.icono, p.zona, k, combate ? 1000.25f : 0.25f, p.pos, &p, false, false};
      if (combate && p.combates[size_t(k)].movido) m.pos = p.combates[size_t(k)].pos;
      if (p.tipo == P::kPersecucion) {   // da la vuelta a su ruta en `segundos`
        float largo = 0;
        const size_t nr = p.ruta.size();
        auto tramo_r = [&](size_t i) { const P::Pos &a = p.ruta[i], &b = p.ruta[(i + 1) % nr]; return std::hypot(env(b[0] - a[0]), env(b[2] - a[2])); };
        for (size_t i = 0; i < nr; ++i) largo += tramo_r(i);
        float s = std::fmod(g_pt.huida[size_t(p.n)].avance / float(p.segundos), 1.0f) * largo;
        for (size_t i = 0; i < nr; ++i) {
          const float l = tramo_r(i);
          if (s > l && i + 1 < nr) { s -= l; continue; }
          const P::Pos &a = p.ruta[i], &b = p.ruta[(i + 1) % nr];
          const float q = l > 0 ? std::min(1.f, s / l) : 0;
          m.pos = {env(a[0] + env(b[0] - a[0]) * q), a[1] + (b[1] - a[1]) * q, env(a[2] + env(b[2] - a[2]) * q)};
          break;
        }
        m.movil = true;
        if (combate) m.radio = 800.25f;
      } else if (en_reto) m.pos = p.ruta[size_t(p.tipo == P::kCarrera ? std::min<int>(g_pt.paso, int(p.ruta.size()) - 1) : k)];
      const float d = dist(m.pos);
      if (m.movil) {   // huye del Heroe, se cansa y entonces se le alcanza; de lejos sigue su ruta con calma
        auto& h = g_pt.huida[size_t(p.n)];
        const bool huye = d < kHuyeDist && !h.cansado;
        h.avance = std::fmod(h.avance + dt * (h.cansado ? kHuyeLento : huye ? kHuyeRapido : 1.f), float(p.segundos));
        h.aliento = std::clamp(h.aliento + (huye ? -dt / kHuyeAguante : dt / kHuyeDescanso), 0.f, 1.f);
        if (h.cansado ? h.aliento >= 1 : h.aliento <= 0) {
          h.cansado = !h.cansado;
          REXLOG_INFO("dbz3 puntos: {}: {} a {:.0f}", p.id, h.cansado ? "se cansa" : "recupera fuerzas", d);
        }
        if (e > 0 && d < presa_d) presa = &p, presa_d = d, presa_pos = m.pos;
      }
      const bool secreto = p.tipo == P::kBusqueda || p.tipo == P::kRecuerdo;
      // Los filtros y la posición son exactamente los de TickPuntos. El mapa no
      // descubre puntos ni añade entradas a los 64 huecos de escenas nativas.
      if (mapa.abierto && (!p.icono || (p.icono & 0xc0) || (!e && d > 4000))) {
        auto [x,y] = proyectar(m.pos[0],m.pos[2]);
        const bool zona = secreto && !e && d > 900;
        if (zona) {
          x = 988.f + 40.f * std::floor((x-968.f)/40.f);
          y = 458.f + 40.f * std::floor((y-438.f)/40.f);
        }
        const int tipo = secreto ? P::kBusqueda : p.tipo;
        if (!std::any_of(mapa.puntos.begin(),mapa.puntos.end(),[&](const auto& a) {
              return a.zona==zona && a.tipo==tipo && std::abs(a.x-x)<.5f && std::abs(a.y-y)<.5f;
            })) mapa.puntos.push_back({tipo,x,y,zona});
      }
      if (secreto && e == 0) {   // sin marca: el ki sube al acercarse
        ki = std::min(ki, d / 3500.f);
        if (d > 900) continue;
      }
      if (e == 0) {
        if (d > 4000) continue;
        g_pt.visto[size_t(p.n)] = true;
        AvisoPunto(std::string(L7("Descubierto: ", "Discovered: ", "Découvert : ", "Entdeckt: ", "Scoperto: ", "Descoberto: ", "発見：")) + P::De(p.nombre), 3500);
        REXLOG_INFO("dbz3 puntos: descubierto {} a {:.0f} (hueco {}.{})", p.id, d, m.palabra >> 16, m.palabra & 0xFFFF);
      }
      if (!m.icono) m.icono = p.tipo == P::kJefe ? 2113 : p.tipo == P::kMaestro || en_reto ? 1601 : p.tipo == P::kTienda || p.tipo == P::kCarrera || secreto ? 2688 : 577;
      if (!en_reto && d < 6000) proximos.push_back({d, &p, m.pos});
      if (!combate && !en_reto && d < cerca_d) cerca = &p, cerca_d = d;
      g_marcas_pt.push_back(m);
    }
    if (g_pt.reto && !en_lista) g_pt.reto = nullptr;

    const auto giro_a = [&](const P::Pos& meta) {
      const float rumbo = float(REX_LOAD_U32(blk + 4560) & 0xFFFF) * 6.2831853f / 65536.f;   // 0 = hacia -z; crece a la izquierda
      return std::remainder(std::atan2(-env(meta[0] - ax), -env(meta[2] - az)) - rumbo, 6.2831853f);
    };
    if (!g_pt.reto && hist.d < 1e8f)
      placa.historia = std::string(L7("Historia", "Story", "Histoire", "Story", "Storia", "História", "ストーリー")) + (hist.rival.empty() ? "" : ": " + hist.rival),
      placa.historia_giro = giro_a(hist.pos);
    if (!g_pt.reto) {
      std::sort(proximos.begin(), proximos.end(), [](const Proximo& a, const Proximo& b) { return a.d < b.d; });
      for (size_t i = 0; i < std::min<size_t>(proximos.size(), 2); ++i)
        placa.cerca.push_back({P::De(proximos[i].p->nombre), giro_a(proximos[i].pos)});
    }
    // Reto con reloj: solo cuenta volando.
    if (const P::Punto* r = g_pt.reto) {
      g_pt.reloj -= dt;
      const int k = std::max(0, EstadoPunto(r->n) - 1), n = int(r->tipo == P::kCarrera ? r->ruta.size() : r->combates.size());
      if (r->tipo == P::kCarrera && plana(r->ruta[size_t(g_pt.paso)]) < 450) {
        REXLOG_INFO("dbz3 puntos: {}: aro {} de {}, quedan {:.1f} s", r->id, g_pt.paso + 1, n, g_pt.reloj);
        if (++g_pt.paso >= n) g_pt.reto = nullptr, PasoPunto(*r, 0, r->premio);
      } else if (g_pt.reloj <= 0) {
        g_pt.reto = nullptr;
        if (r->tipo == P::kDefensa) GuardarPunto(r->n, 1, {});
        AvisoPunto(L7("Se acabó el tiempo", "Time's up", "Temps écoulé", "Zeit abgelaufen", "Tempo scaduto", "Tempo esgotado", "タイムアップ"));
        REXLOG_INFO("dbz3 puntos: {}: tiempo agotado", r->id);
      }
      if (g_pt.reto) {
        char b[32];
        std::snprintf(b, sizeof b, "%d / %d    %d:%02d", r->tipo == P::kCarrera ? g_pt.paso : k, n, int(g_pt.reloj) / 60, int(g_pt.reloj) % 60);
        placa.reloj = b, placa.barra = std::clamp(g_pt.reloj / float(r->segundos), 0.f, 1.f);
        const P::Pos& meta = r->ruta[size_t(std::min(r->tipo == P::kCarrera ? g_pt.paso : k, int(r->ruta.size()) - 1))];
        placa.giro = giro_a(meta);
      }
    } else if (presa) {
      const auto& h = g_pt.huida[size_t(presa->n)];
      placa.reloj = h.cansado ? L7("¡Se cansa: alcánzalo!", "It's tiring: catch up!", "Il fatigue : rattrape-le !", "Er wird müde: hol ihn ein!", "È stanco: raggiungilo!", "Cansou: alcance-o!", "疲れた！追いつけ！")
                              : L7("¡Huye de ti!", "It's getting away!", "Il s'enfuit !", "Er flieht!", "Sta scappando!", "Está fugindo!", "逃げている！");
      placa.barra = h.aliento;
      placa.giro = giro_a(presa_pos);
    } else if (ki < 1.f && !cerca) {
      placa.reloj = L7("Sientes un ki extraño", "You sense a strange ki", "Tu sens un ki étrange", "Du spürst ein seltsames Ki", "Senti un ki strano",
                       "Você sente um ki estranho", "奇妙な気を感じる");
      placa.barra = 1.f - ki;
    }

    // La marca que lanzaria A en el juego (misma funcion): si es nuestra, su placa; si es de la historia, no se toca nada.
    uint32_t nativa = 0;
    if (hist_cerca || std::any_of(g_marcas_pt.begin(), g_marcas_pt.end(), [&](const MarcaPunto& m) { return dist(m.pos) < 1100; })) {
      const PPCContext guard = ctx;
      ctx.r3.u64 = REX_LOAD_U32(dbz3::GA(0x82479A60) + 180);   // el mismo argumento que 821C4DA0
      DBZ3_CALL2(sub_821C2B80, dbz3eu_sub_821C1968)(ctx, base);
      nativa = ctx.r3.u32;
      ctx = guard;
    }
    // Justo en el centro, hasta una marca de adorno (radio 0.25) puede ganar la
    // prueba nativa de distancia. Su código prestado abriría un combate opcional.
    // Si es la marca del punto cercano, dejar que su placa atienda A como alrededor.
    if (nativa && cerca && !g_pt.reto && f(nativa + 12) == 0.25f) {
      for (const MarcaPunto& m : g_marcas_pt)
        if (m.p == cerca && m.radio == 0.25f && m.palabra == REX_LOAD_U32(nativa) &&
            uint32_t(m.icono) == REX_LOAD_U32(nativa + 4)) {
          nativa = 0;
          break;
        }
    }
    const P::Punto* p = nullptr;
    int k = 0;
    if (nativa) {
      for (const MarcaPunto& m : g_marcas_pt)
        if (m.radio > 1 && m.palabra == SinReintento(REX_LOAD_U32(nativa))) p = m.p, k = m.k;
      for (const auto& [w, rival] : hist_rivales)
        if (!p && w == SinReintento(REX_LOAD_U32(nativa)))
          placa.luchar = std::string(L7("Luchar", "Fight", "Combattre", "Kämpfen", "Combatti", "Lutar", "戦う")) + (rival.empty() ? "" : ": " + rival);
    } else if (!g_pt.reto && cerca) p = cerca, k = std::max(0, EstadoPunto(cerca->n) - 1);
    if (p) {
      placa.titulo = P::De(p->nombre), placa.texto = P::De(p->texto);
      placa.cuenta = g_pt.reto ? placa.reloj : std::to_string(hechos) + " / " + std::to_string(total);
      const bool x = !nativa && (pulsado & 0x4000);   // A, el mismo boton con el que el mapa lanza sus marcas
      if (nativa) {
        const P::Combate& c = p->combates[size_t(k)];
        placa.cara = c.rival;
        placa.x = c.objetivo > 0 ? L7("Aceptar la prueba", "Take the trial", "Relever l'épreuve", "Prüfung annehmen", "Accetta la prova", "Aceitar a prova", "試練に挑む")
                                 : L7("Combatir", "Fight", "Combattre", "Kämpfen", "Combatti", "Lutar", "戦う");
        if (c.objetivo > 0) placa.texto = P::TextoObjetivo(c.objetivo, c.valor);
        P::Premio pr = c.premio;
        if (size_t(k) + 1 == p->combates.size()) {   // el ultimo combate da tambien el premio del punto
          pr.zenie += p->premio.zenie, pr.ph += p->premio.ph, pr.exp += p->premio.exp, pr.entreno += p->premio.entreno;
          if (pr.desbloqueo.empty()) pr.desbloqueo = p->premio.desbloqueo;
        }
        placa.premio = TextoPremio(pr);
      } else if (p->tipo == P::kTienda) {   // las ofertas van en orden: comprada una, sale la siguiente
        const P::Oferta& o = p->venta[size_t(std::min<int>(k, int(p->venta.size()) - 1))];
        placa.texto = o.desbloqueo.empty() ? TextoPh(o.ph) : P::NombreDesbloqueo(o.desbloqueo);
        placa.x = L7("Comprar", "Buy", "Acheter", "Kaufen", "Compra", "Comprar", "買う");
        placa.premio = std::to_string(o.precio) + " Zenie  (" + L7("tienes ", "you have ", "tu as ", "du hast ", "hai ", "tens ", "所持 ") + std::to_string(g_pt.v.zenie) + ")";
        if (x) {
          P::Premio pr;
          pr.desbloqueo = o.desbloqueo, pr.ph = o.ph;
          if (g_pt.v.zenie < o.precio) AvisoPunto(L7("No tienes bastante Zenie", "Not enough Zenie", "Pas assez de Zenie", "Nicht genug Zenie", "Zenie insufficienti", "Zenie insuficiente", "ゼニーが足りない"), 2500);
          else if (GuardarPunto(p->n, 2 + k, pr, o.precio)) AvisoPunto(placa.texto);
        }
      } else if (p->tipo == P::kCarrera || p->tipo == P::kDefensa) {
        placa.x = L7("Empezar", "Start", "Commencer", "Starten", "Inizia", "Começar", "開始");
        placa.premio = TextoPremio(p->premio);
        if (x) g_pt.reto = p, g_pt.paso = 0, g_pt.reloj = float(p->segundos), placa.titulo.clear();
      } else {
        placa.x = L7("Examinar", "Examine", "Examiner", "Untersuchen", "Esamina", "Examinar", "調べる");
        if (x) PasoPunto(*p, 0, p->premio);
      }
      if (x) {
        REXLOG_INFO("dbz3 puntos: A en {}", p->id);
        REX_STORE_U16(boton, uint16_t(pulsado & ~0x4000));
      }
    }
    if (ahora >= g_pt.aviso_hasta && !g_pt.reto && !g_pt.cola.empty()) AvisoPunto(g_pt.cola.front(), 5000), g_pt.cola.erase(g_pt.cola.begin());
    if (ahora < g_pt.aviso_hasta && !g_pt.reto) {
      if (placa.titulo.empty()) placa.aviso = g_pt.aviso, placa.barra = -1;
      else placa.texto = g_pt.aviso;   // junto a la tienda: «No tienes bastante Zenie» o lo comprado
    }
    if (static const bool traza = std::getenv("DBZ3_TRACE_MAPA_POI") != nullptr; traza) {
      static int anterior = -1;
      const int modo = int(REX_LOAD_U32(dbz3::GA(0x82479A60)+224));
      const int estado = 2*modo + int(mapa.abierto);
      if (anterior != estado) {
        anterior = estado;
        REXLOG_INFO("dbz3 mapa POI: modo {} visible {} tramo {} planeta {} escala {} opcionales {} nativos {}",
                    modo, mapa.abierto, tramo, planeta, escala,
                    std::count_if(mapa.puntos.begin(),mapa.puntos.end(),[](const auto& a){return a.tipo!=P::kSenalHistoria;}),
                    mapa.nativos.size());
        for (const auto& a : mapa.puntos)
          REXLOG_INFO("dbz3 mapa POI: tipo {} zona {} lienzo {:.1f} {:.1f}",a.tipo,a.zona,a.x,a.y);
      }
    }
    placa.ms = ahora;
  }

  // La tabla nativa queda igual a lo pedido: sobran las viejas, faltan las nuevas, las que huyen solo se mueven.
  // El mapa da la vuelta cada 16000, pero la prueba de vista (sub_82084FB0) no: la marca se escribe en la copia mas cercana al Heroe.
  for (MarcaPunto& m : g_marcas_pt) m.pos[0] = ax + env(m.pos[0] - ax), m.pos[2] = az + env(m.pos[2] - az);
  const PPCContext saved = ctx;
  int libres = 0;
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t m = marks + 64 * i, w = REX_LOAD_U32(m);
    if (w == 0xFFFFFFFFu) { ++libres; continue; }
    const float radio = f(m + 12);
    const bool nuestra = (w >> 16) >= 2400 && (w >> 16) < 2405 && radio > 0 && radio < 2000 && radio - std::floor(radio) == 0.25f;
    const auto it = std::find_if(g_marcas_pt.begin(), g_marcas_pt.end(), [&](const MarcaPunto& x) { return x.palabra == SinReintento(w); });
    if (!nuestra) { if (it != g_marcas_pt.end()) it->hecha = true; continue; }   // la palabra ya la usa el juego: se le respeta
    if (it != g_marcas_pt.end() && w == it->palabra && REX_LOAD_U32(m + 4) == uint32_t(it->icono) && radio == it->radio &&
        (it->movil || (std::fabs(env(f(m + 16) - it->pos[0])) < 1 && std::fabs(env(f(m + 24) - it->pos[2])) < 1))) {
      it->hecha = true;
      for (uint32_t j = 0; j < 3; ++j) REX_STORE_U32(m + 16 + 4 * j, std::bit_cast<uint32_t>(it->pos[j]));
      continue;
    }
    g_marca_viva = 0xFFFFFFFFu;
    ctx.r3.u64 = w;
    DBZ3_CALL_EU(sub_821C2828)(ctx, base);
    ctx = saved;
    ++libres;
  }
  for (const MarcaPunto& m : g_marcas_pt) {
    if (m.hecha || libres < 4) continue;   // siempre queda sitio para la historia
    --libres;
    ctx.r1.u32 -= 256;
    REX_STORE_U32(ctx.r1.u32, saved.r1.u32);
    const uint32_t pos = ctx.r1.u32 + 96;
    for (uint32_t j = 0; j < 4; ++j) REX_STORE_U32(pos + 4 * j, std::bit_cast<uint32_t>(j < 3 ? m.pos[j] : 1.0f));
    ctx.r3.u64 = m.palabra, ctx.r4.u64 = uint32_t(m.icono), ctx.r5.u64 = uint32_t(m.zona), ctx.r6.u64 = pos, ctx.f1.f64 = m.radio;
    DBZ3_CALL_EU(sub_821C2778)(ctx, base);
    ctx = saved;
    REXLOG_INFO("dbz3 puntos: marca {}.{} de {} creada (icono {})", m.palabra >> 16, m.palabra & 0xFFFF, m.p->id, m.icono);
  }
  std::lock_guard<std::mutex> lk(g_placa_mu);
  g_placa = std::move(placa);
}
}  // namespace dbz3::campaigns

// Dialogo del combate (op 21): el de la escena prestada habla de otro rival. Con un punto en marcha no se abre (la op 22 admite que no exista).
DBZ3_HOOK(sub_82155C70, dbz3eu_sub_82155C30) {
  if (dbz3::campaigns::g_pt.pelea) { ctx.r3.u64 = 1; return; }
  orig(ctx, base);
}
// Datos del combate -> luchadores (op 16): antes de leerlos se escribe el rival del punto en la ficha ya cargada de la escena.
DBZ3_HOOK(sub_8215B760, dbz3eu_sub_8215B720) {
  dbz3::ficha98::LecturaDU lectura(base,true);
  const auto* p = dbz3::campaigns::g_pt.pelea;
  if ((p || dbz3::whatif::Activa()) && ctx.r3.u32 && ctx.r4.u32) {
    const uint32_t ev = REX_LOAD_U32(ctx.r4.u32 + 44), lado = (REX_LOAD_U32(ev) - 1) & 1, idx = REX_LOAD_U32(REX_LOAD_U32(ctx.r3.u32));
    const uint32_t h = 0x82439CC8u + 1096 + 52 * (2 * idx + lado);   // la misma direccion en US y EU
    const uint32_t ficha = REX_LOAD_U32(h) ? REX_LOAD_U32(h + 4 * (uint32_t(int16_t(REX_LOAD_U16(dbz3::GA(0x824BA110) + 0x2C088))) + 5)) : 0;
    if (ficha && lado == 1) dbz3::whatif::Obligadas(base, ficha);
    if (ficha && p) {
      const auto& c = p->combates[size_t(dbz3::campaigns::g_pt.k)];
      auto w = [&](uint32_t o, int v) { REX_STORE_U32(ficha + o, uint32_t(v)); };
      const float n = float(c.nivel), t = (n - 1) / 98.f;
      // curva de los rivales nativos (niveles 1, 24 y 99 medidos): vida -2000 / 0 / +4000 sobre 3000
      static constexpr int kTope[] = {18, 80, 35, 44, 28, 13};
      if (lado == 0) {
        REX_STORE_U32(h + 16, uint32_t(c.rival));
        w(0, int(n < 24 ? -2000 + 2000 * (n - 1) / 23 : 4000 * (n - 24) / 75));
        for (uint32_t i = 0; i < 6; ++i) w(4 + 4 * i, int(float(kTope[i]) * t + 0.5f));
        w(28, c.forma), w(32, c.traje), w(72, c.forma);
        uint32_t caps = 0;
        const uint32_t tab = dbz3::GA(0x8234ABB8) + 96u * uint32_t(c.rival);
        for (uint32_t i = 0; i < 7; ++i) w(44 + 4 * i, -1);
        if (c.rival < 105)   // capsulas de serie del luchador, como el Duelo (hub.cpp)
          for (uint32_t i = 0; i < std::min<uint32_t>(REX_LOAD_U16(tab + 80), 7); ++i)
            if (const uint16_t cap = REX_LOAD_U16(tab + 82 + 2 * i)) w(44 + 4 * caps++, cap);
        w(40, int(caps));
        w(80, c.exp > 0 ? c.exp : int(2.6f * n * n)), w(84, c.nivel);
      }
      w(112, c.escenario), w(124, c.tiempo), w(128, c.condicion);
      REXLOG_INFO("dbz3 puntos: lado {} de {}: rival {} forma {} nivel {} escenario {} condicion {}", lado, p->id, c.rival, c.forma, c.nivel, c.escenario, c.condicion);
    }
  }
  orig(ctx, base);
}
