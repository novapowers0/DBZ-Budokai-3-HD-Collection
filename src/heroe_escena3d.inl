// SPDX-License-Identifier: MIT
// Incluido en pasarela_nave.cpp tras charla3d.inl. Ver heroe_escena3d.h.
#include "roster_ext.h"
namespace dbz3::heroe_escena3d {
using namespace dbz3::pasarela::nave;
namespace {
struct FigDato {
  int fid = -1;  // -1: el guerrero del jugador
  ps2::V3 pos{};
  float giro = 0, esc = 1;
  int clip = 0;
  float desde = 0, hasta = 0, vaiven = 6;  // cuadros: entra de «desde» a «hasta» y se queda respirando «vaiven» cuadros
  bool sigue = true;                       // sin «hasta»: el clip en bucle
  float habla[2] = {0, 0};
  std::array<int, 5> nat{-1, 0, 0, 292, 0};  // para el motor del juego: id, traje, forma, banco y clip (el Héroe, en guardia de Goku)
};
struct Bola { ps2::V3 pos{}; float r = 1; ImVec4 color{1, 1, 1, 1}; bool delante = false; int dragon = 0, manos = -1; };
struct Plano { ps2::V3 ojo[2]{}, mira[2]{}; float fov = 36; int habla = -1; };
struct Dato {
  std::vector<FigDato> fig;
  std::vector<Plano> planos;
  std::vector<Bola> bolas;
  ps2::V3 ojo[2]{}, mira[2]{};
  float fov = 36, dura = 14;
  int escenario = 0;
  float gira = 0;
  ImVec4 tinte{1, 1, 1, 1}, tinte_fig{1, 1, 1, 1}, velo{0, 0, 0, 0};
};
struct Modelo {
  SkB3 sk;
  Tk tk;
  bool ok = false;
  void* dibujante = nullptr;  // el que creó sus texturas
  std::vector<unsigned char> tex_usada;   // 1 si la malla usa esa textura; las demas no se suben
  size_t tex_siguiente = 0;
  bool tex_listas = false;
  std::chrono::steady_clock::time_point desde{};
};
struct Tarea { std::string id; std::future<Modelo> f; bool memoria; };
struct Pedida { std::string clave, titulo; };

std::mutex g_mu;            // Pedir llega del hilo del juego
Pedida g_pedida;
std::vector<std::string> g_historia;  // todas las escenas de la historia en curso, para adelantar sus modelos a disco
bool g_nueva = false;

// Desde aquí, sólo hilo de dibujo.
Pedida g_actual;
Dato g_dato;
std::map<std::string, Modelo> g_modelos;  // «e:clave» decorado, «f:fid» figura
// Miniaturas del catálogo What-If, ya montadas.
struct Mini { Dato d; bool hay = false; ImDrawList* dl = nullptr; ImVec2 p0, p1; double desde = 0; bool avisada = false; };
std::map<std::string, Mini> g_minis;
// Otro panel puede haber mandado pintar estas texturas en este mismo fotograma: se destruyen en el siguiente.
std::list<std::pair<int, std::map<std::string, Modelo>>> g_tirar;
void TirarViejos() { std::erase_if(g_tirar, [](const auto& x) { return x.first != ImGui::GetFrameCount(); }); }
void SoltarModelos() {
  for (auto& [clave, m] : g_minis) if (m.dl) IM_DELETE(m.dl), m.dl = nullptr;   // apuntan a esas texturas
  if (!g_modelos.empty()) g_tirar.emplace_back(ImGui::GetFrameCount(), std::exchange(g_modelos, {}));
}
std::vector<Tarea> g_tareas;
std::vector<std::string> g_cola;
std::set<std::string> g_fallo, g_en_disco;
double g_desde = -1, g_pedido_t = 0, g_vista_t = -1;  // cuándo se pidió, y cuándo empezó a verse la narración
int g_visto = -10, g_menu = -1000;
bool g_pintada = false;
std::shared_ptr<const NatEscena> g_nativa;  // con g_mu
std::atomic<int> g_nat_version{0}, g_nat_estado{0};
std::atomic<bool> g_propia{false};
float g_entro = 1;   // lo que se ve ya de la escena del dibujante propio, de 0 a 1

// Las escenas de un What-If van en su mod: mods/whatif_x/escenas3d.toml, con claves «whatif_x_loquesea».
bool ConEscenas(const std::string& mod) { return mod.starts_with("historia_heroe_") || mod.starts_with("whatif_"); }
std::filesystem::path Datos(const std::string& clave) {
  std::error_code ec;
  std::string mod = clave.starts_with("whatif_") ? clave : std::string();
  while (!mod.empty()) {
    if (const auto p = dbz3::ModsRoot() / mod / "escenas3d.toml"; std::filesystem::exists(p, ec)) return p;
    const auto corte = mod.rfind('_');
    mod.resize(corte == std::string::npos ? 0 : corte);
  }
  return dbz3::ModsRoot().parent_path() / "mod center hd" / "campanas" / "escenas3d.toml";
}

ps2::V3 Vec(const toml::node_view<const toml::node>& n, ps2::V3 d = {}) {
  const auto* a = n.as_array();
  if (!a || a->size() < 3) return d;
  return {float((*a)[0].value_or(0.0)), float((*a)[1].value_or(0.0)), float((*a)[2].value_or(0.0))};
}
ImVec4 Color(const toml::node_view<const toml::node>& n, ImVec4 d) {
  const auto* a = n.as_array();
  if (!a || a->size() < 3) return d;
  const auto v = Vec(n);
  return {v.x, v.y, v.z, a->size() > 3 ? float((*a)[3].value_or(1.0)) : 1.f};
}
// Número de luchador y primer modelo del personaje o traje añadido `mod` en el reparto montado (cambian de un PC a otro); {-1, -1} si no está.
std::pair<int, int> DeMod(const std::string& mod) {
  std::ifstream in(dbz3::ModsRoot() / "_roster" / "roster.toml");
  bool suyo = false;
  int id = -1;
  for (std::string l; std::getline(in, l);) {
    if (l.starts_with("# ")) suyo = l.find("(mod " + mod + ")") != std::string::npos;
    else if (suyo && l.starts_with("id = ")) id = std::atoi(l.c_str() + 5);
    else if (suyo && (l.starts_with("modelos = [") || l.starts_with("traje_formas = ["))) return {id, std::atoi(l.c_str() + l.find('[') + 1)};
  }
  return {-1, -1};
}

bool LeerDato(const std::string& clave, Dato& d) {
  try {
    std::ifstream in(Datos(clave), std::ios::binary);
    if (!in) return false;
    const toml::table t = toml::parse(in);
    const toml::table* e = t[clave].as_table();
    if (!e) return false;
    const auto n = [&](const char* k) { return toml::node_view<const toml::node>(e->get(k)); };
    d = {};
    const auto plano = [&](const toml::table& x) {
      const auto m = [&](const char* k) { return toml::node_view<const toml::node>(x.get(k)); };
      Plano p;
      p.ojo[0] = Vec(m("ojo0")), p.mira[0] = Vec(m("mira0"));
      p.ojo[1] = Vec(m("ojo1"), p.ojo[0]), p.mira[1] = Vec(m("mira1"), p.mira[0]);
      p.fov = std::clamp(float(m("fov").value_or(36.0)), 5.f, 120.f), p.habla = int(m("habla").value_or(int64_t(-1)));
      return p;
    };
    if (const auto* a = n("planos").as_array())
      for (const auto& x : *a)
        if (const auto* p = x.as_table()) d.planos.push_back(plano(*p));
    const Plano uno = d.planos.empty() ? plano(*e) : d.planos[0];   // el dibujante propio y las miniaturas usan solo el primero
    for (int i = 0; i < 2; ++i) d.ojo[i] = uno.ojo[i], d.mira[i] = uno.mira[i];
    d.fov = uno.fov;
    d.dura = std::max(1.f, float(n("dura").value_or(14.0)));
    d.gira = float(n("gira").value_or(0.0)) * 3.14159265f / 180;
    d.escenario = int(n("escenario").value_or(int64_t(0)));
    d.tinte = Color(n("tinte"), d.tinte), d.tinte_fig = Color(n("tinte_fig"), d.tinte), d.velo = Color(n("velo"), d.velo);
    if (const auto* a = n("fig").as_array())
      for (const auto& x : *a)
        if (const auto* f = x.as_table()) {
          const auto m = [&](const char* k) { return toml::node_view<const toml::node>(f->get(k)); };
          FigDato g;
          g.fid = int(m("fid").value_or(int64_t(-1)));
          g.pos = Vec(m("pos"));
          g.giro = float(m("giro").value_or(0.0)) * 3.14159265f / 180;
          g.esc = float(m("esc").value_or(1.0)) * (g.fid < 0 ? dbz3::heroe::EscalaTalla() : 1.f);
          g.clip = std::clamp(int(m("clip").value_or(int64_t(0))), 0, g.fid < 0 ? 8 : 7);  // 8: brazos en alto, sólo el héroe
          g.sigue = !f->contains("hasta") && !f->contains("cuadro");
          g.hasta = float(m("hasta").value_or(m("cuadro").value_or(0.0)));
          g.desde = std::clamp(float(m("desde").value_or(double(g.hasta) - 24)), 0.f, std::max(0.f, g.hasta));
          g.vaiven = float(m("vaiven").value_or(6.0));
          if (const auto* h = m("habla").as_array(); h && h->size() == 2)
            g.habla[0] = float((*h)[0].value_or(0.0)), g.habla[1] = float((*h)[1].value_or(0.0));
          if (const auto* a = m("nat").as_array(); a && a->size() == 5)
            for (size_t i = 0; i < 5; ++i) g.nat[i] = int((*a)[i].value_or(int64_t(0)));
          if (const auto mod = m("mod").value<std::string>()) {
            const auto [id, fid] = DeMod(*mod);
            if (id < 0 || fid <= 0) return false;   // sin ese personaje la escena contaría otra cosa: la imagen de siempre
            g.fid = fid, g.nat[0] = id, g.nat[1] = g.nat[2] = 0;
          }
          // El traje de un What-If: si su mod falta, la misma figura con el suyo de siempre.
          if (const auto traje = m("traje").value<std::string>()) {
            const auto [id, fid] = DeMod(*traje);
            const int k = fid > 0 ? dbz3::roster::TrajeDeModelo(id, fid) : -1;
            if (k >= 0) g.fid = fid, g.nat[0] = id, g.nat[1] = k;   // la forma, la de `nat`: el traje puede traer un modelo por forma
          }
          d.fig.push_back(g);
        }
    if (const auto* a = n("bolas").as_array())
      for (const auto& x : *a)
        if (const auto* f = x.as_table()) {
          const auto m = [&](const char* k) { return toml::node_view<const toml::node>(f->get(k)); };
          d.bolas.push_back({Vec(m("pos")), float(m("r").value_or(1.0)), Color(m("color"), {1, 1, 1, 1}), m("delante").value_or(false),
                             std::clamp(int(m("dragon").value_or(int64_t(0))), 0, 7), int(m("manos").value_or(int64_t(-1)))});
        }
    return true;
  } catch (const std::exception& e) {
    REXLOG_WARN("dbz3 escena3d: {} no se puede leer: {}", clave, e.what());
    return false;
  }
}

// Con los datos nativos de todas sus figuras, la escena la dibuja el juego. Con g_mu.
void Publicar(const std::string& clave, const Dato& d) {
  g_nativa.reset(), g_nat_estado = 0, g_propia = false;
  const int v = ++g_nat_version;
  const auto propia = [&](const char* motivo) { if (!clave.empty()) REXLOG_WARN("dbz3 escena nativa: {} no se puede: {}; sigue el dibujante propio", clave, motivo); };
  static const bool no = std::getenv("DBZ3_TEST_NATIVA") && std::atoi(std::getenv("DBZ3_TEST_NATIVA")) == 0;
  if (no || dbz3::g_guest_eu || d.fig.empty() || d.fig.size() > 4 || !d.escenario) return propia("datos");
  auto e = std::make_shared<NatEscena>();
  // El dibujante propio gira el decorado; el del juego lo deja quieto y gira alrededor cámara y figuras.
  const float c = std::cos(d.gira), s = std::sin(d.gira);
  const auto girado = [&](const ps2::V3& p) { return std::array<float, 3>{p.x * c + p.z * s, p.y, p.z * c - p.x * s}; };
  for (const auto& f : d.fig) {
    if (f.fid >= 0 ? f.nat[0] < 0 : f.clip != 0 && f.nat[4] == 0) return propia("figura sin nat");
    e->fig.push_back({f.fid < 0, f.nat[0], f.nat[1], f.nat[2], f.nat[3], f.nat[4], girado(f.pos), f.giro + d.gira, f.esc, f.desde, f.hasta, f.vaiven, f.sigue, {f.habla[0], f.habla[1]}});
  }
  for (int i = 0; i < 2; ++i) e->ojo[i] = girado(d.ojo[i]), e->mira[i] = girado(d.mira[i]);
  for (const auto& p : d.planos) {
    auto& q = e->planos.emplace_back();
    for (int i = 0; i < 2; ++i) q.ojo[i] = girado(p.ojo[i]), q.mira[i] = girado(p.mira[i]);
    q.fov = p.fov, q.habla = p.habla;
  }
  e->pagina = campaigns::NarracionPagina();
  e->version = v, e->escenario = d.escenario, e->clave = clave, e->fov = d.fov, e->dura = d.dura;
  g_nativa = std::move(e);
}

// En un hilo: prepara el archivo si falta y, con `memoria`, lo lee.
Modelo Trabajar(std::string id, bool memoria) {
  Modelo m;
  std::error_code ec;
  const bool escena = id[0] == 'e';
  const std::string n = id.substr(2);
  std::filesystem::path sk, tk;
  if (escena) {
    sk = RutaCharla("", 0, "").parent_path().parent_path() / "escena3d" / ("esc_" + n + ".sk");
    std::filesystem::create_directories(sk.parent_path(), ec);
    const auto hecho = std::filesystem::last_write_time(sk, ec);
    if ((ec || hecho < std::filesystem::last_write_time(Datos(n), ec)) &&
        !CorrerVista("../escena3d_horno.py", L"--clave " + std::wstring(n.begin(), n.end()) + L" --salida \"" + sk.parent_path().wstring() + L"\""))
      return m;
  } else {
    const int fid = std::atoi(n.c_str());
    sk = RutaCharla("sk_", fid, ".sk"), tk = RutaCharla("tk_", fid, ".tk");
    std::filesystem::create_directories(sk.parent_path(), ec);
    if ((!std::filesystem::exists(sk, ec) || !std::filesystem::exists(tk, ec)) &&
        !CorrerVista("../vista_charla_ar.py", L"--fid " + std::to_wstring(fid) + L" --salida \"" + sk.parent_path().wstring() + L"\""))
      return m;
  }
  if (!memoria) {
    m.ok = std::filesystem::exists(sk, ec);
    return m;
  }
  m.sk = LeerSkCpu(sk);
  m.ok = !m.sk.malla.tris.empty() && (escena || (LeerTk(tk, m.tk) && m.tk.nb == m.sk.suf.size() && m.tk.clip[0].cuadros));
  if (!m.ok) std::filesystem::remove(escena ? sk : tk, ec);  // caché propia dañada: se rehace la próxima vez
  if (m.ok && !escena) m.sk.posada.tris = m.sk.malla.tris;
  // El horno guarda la luz pintada del escenario (color de cada vértice) en el sitio de la normal.
  if (escena)
    for (auto& t : m.sk.malla.tris) {
      t.con_color = true;
      for (int c = 0; c < 3; ++c) t.col[c] = ImGui::ColorConvertFloat4ToU32({t.n[c].x, t.n[c].y, t.n[c].z, 1});
    }
  return m;
}

bool EnMarcha(const std::string& id) {
  return std::any_of(g_tareas.begin(), g_tareas.end(), [&](const auto& t) { return t.id == id; });
}
// 1 listo, 0 en camino, -1 no hay.
int Listo(const std::string& id) {
  const auto it = g_modelos.find(id);
  if (it == g_modelos.end()) {
    if (g_fallo.contains(id)) return -1;
    if (!EnMarcha(id)) g_tareas.push_back({id, std::async(std::launch::async, Trabajar, id, true), true});
    return 0;
  }
  void* dibujante = dbz3::launcher::PreviewDrawer();
  if (!dibujante) return 0;
  auto& m = it->second;
  if (dibujante != m.dibujante)
    m.sk.tx.clear(), m.tex_usada.clear(), m.tex_siguiente = 0, m.tex_listas = false, m.dibujante = dibujante;
  if (m.tex_listas) return 1;
  if (m.tex_usada.empty() && !m.sk.imgs.empty()) {
    // CIERRE50-V1: solo se suben las texturas que algun triangulo usa (en las figuras de B3 son 8-19 de
    // 31-71). Los huecos quedan vacios para no mover los indices t.tex; Poner salta las vacias.
    m.tex_usada.assign(m.sk.imgs.size(), 0);
    for (const auto& t : m.sk.malla.tris)
      if (t.tex >= 0 && size_t(t.tex) < m.tex_usada.size()) m.tex_usada[size_t(t.tex)] = 1;
    m.sk.tx.resize(m.sk.imgs.size());
  }
  static int cuadro = -1;
  static double gastado = 0;
  if (cuadro != ImGui::GetFrameCount()) cuadro = ImGui::GetFrameCount(), gastado = 0;
  while (m.tex_siguiente < m.sk.imgs.size()) {
    const size_t i = m.tex_siguiente;
    if (!m.tex_usada[i]) {
      ++m.tex_siguiente;
      continue;
    }
    if (gastado > (g_desde < 0 ? 12 : 4)) return 0;  // ms por fotograma entre todos los modelos
    const auto t0 = std::chrono::steady_clock::now();
    auto tex = ps2::Crear(m.sk.imgs[i], false);
    if (!tex) return 0;
    m.sk.tx[i] = std::move(tex);
    ++m.tex_siguiente;
    gastado += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  m.tex_listas = true;
  REXLOG_INFO("dbz3 escena3d: {} listo: {} texturas subidas de {} en {:.2f} s", id,
              size_t(std::count(m.tex_usada.begin(), m.tex_usada.end(), 1)), m.sk.imgs.size(),
              std::chrono::duration<double>(std::chrono::steady_clock::now() - m.desde).count());
  return 1;
}

std::vector<std::string> Piezas(const std::string& clave, const Dato& d) {
  std::vector<std::string> v{"e:" + clave};
  for (const auto& f : d.fig)
    if (f.fid >= 0 && std::find(v.begin(), v.end(), "f:" + std::to_string(f.fid)) == v.end()) v.push_back("f:" + std::to_string(f.fid));
  return v;
}

void Latido() {
  TirarViejos();
  bool adelanto = false;
  for (size_t i = 0; i < g_tareas.size();) {
    auto& t = g_tareas[i];
    if (t.f.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      adelanto |= !t.memoria, ++i;
      continue;
    }
    auto m = t.f.get();
    if (!m.ok) {
      g_fallo.insert(t.id);
      REXLOG_WARN("dbz3 escena3d: {} no disponible", t.id);
    } else {
      g_en_disco.insert(t.id);
      if (t.memoria) g_modelos[t.id] = std::move(m), g_modelos[t.id].desde = std::chrono::steady_clock::now();
    }
    g_tareas.erase(g_tareas.begin() + std::ptrdiff_t(i));
  }
  // Lo de las escenas siguientes, a disco y de uno en uno; nunca mientras se espera la escena en curso.
  if (adelanto || std::any_of(g_tareas.begin(), g_tareas.end(), [](const auto& t) { return t.memoria; })) return;
  // Sólo en los menús del Héroe o con la escena a la vista: nunca le quita procesador a un combate.
  if (std::min(ImGui::GetFrameCount() - g_menu, ImGui::GetFrameCount() - g_visto) > 10) return;
  while (!g_cola.empty()) {
    const std::string id = g_cola.front();
    g_cola.erase(g_cola.begin());
    if (g_en_disco.contains(id) || g_fallo.contains(id) || g_modelos.contains(id)) continue;
    g_tareas.push_back({id, std::async(std::launch::async, Trabajar, id, false), false});
    break;
  }
}

// Cuadro del clip en el segundo t, con decimales.
float CuadroDe(const FigDato& f, const Tk::Clip& c, float t) {
  const float fin = float(c.cuadros - 1);
  if (f.sigue) return c.bucle ? std::fmod(t * 60.f, float(c.cuadros)) : std::min(t * 60.f, fin);
  const float hasta = std::min(f.hasta, fin), desde = std::min(f.desde, hasta), entra = (hasta - desde) / 60.f;
  if (t < entra) return desde + t * 60.f;
  return std::max(0.f, hasta - f.vaiven * (.5f - .5f * std::cos((t - entra) * 1.9f)));
}

float g_pagina_t = 0;  // cuándo salió la página de texto que se lee: la boca vuelve a moverse con cada una

// La figura posada en `sk.posada`.
void Posar(Modelo& m, const FigDato& f, float t, int plaza) {
  const auto& c = m.tk.clip[m.tk.clip[f.clip].cuadros ? f.clip : 0];
  const float q = CuadroDe(f, c, t);
  const uint32_t a = std::min(uint32_t(q), c.cuadros - 1), b = a + 1 < c.cuadros ? a + 1 : c.bucle ? 0 : a;
  const auto *ma = c.m.data() + size_t(a) * m.tk.nb, *mb = c.m.data() + size_t(b) * m.tk.nb;
  static std::vector<ps2::M34> w;
  w.resize(m.tk.nb);
  for (size_t i = 0; i < w.size(); ++i) {
    // Las alas de Cell y de los Cell Jr. no traen giro en ningún clip (todo ceros): van con el de reposo del modelo.
    const auto& r = ma[i].m;
    const bool mudo = std::abs(r[0]) + std::abs(r[1]) + std::abs(r[2]) + std::abs(r[4]) + std::abs(r[5]) + std::abs(r[6]) < .01f;
    const ps2::M34 l = mudo ? m.sk.esq.local[i] : MezclaM34(ma[i], mb[i], q - float(a));
    const int p = m.sk.esq.padre[i];
    w[i] = p >= 0 ? w[size_t(p)] * l : l;
  }
  if (!m.sk.boca_h.empty()) {
    const float th = t - g_pagina_t;
    const bool habla = th > f.habla[0] && th < f.habla[1];
    const int de = g_boca_fig;
    g_boca_fig = 7400 + plaza;  // id propio, como los de los diálogos 3D
    g_boca_b2[g_boca_fig] = habla ? int((uint32_t(t * 11.f) * 2654435761u >> 27) % 6) : 0;
    BocaLips(m.sk, w);
    g_boca_b2.erase(g_boca_fig);
    g_boca_fig = de;
  }
  for (size_t i = 0; i < m.sk.malla.tris.size(); ++i) {
    const auto& o = m.sk.malla.tris[i];
    auto& d = m.sk.posada.tris[i];
    for (int k = 0; k < 3; ++k) d.p[k] = w[o.hueso[k]].por(o.p[k]), d.n[k] = w[o.hueso[k]].gira(o.n[k]);
  }
}

// Sombra en el suelo: la silueta vista desde la luz, en una rejilla suavizada.
void Sombra(ImDrawList* dl, const ps2::Camara& cam, const ps2::Malla& malla, const FigDato& f) {
  constexpr int N = 56;
  const float co = std::cos(f.giro) * f.esc, se = std::sin(f.giro) * f.esc;
  static std::vector<ImVec2> p;
  p.clear();
  ImVec2 a{1e9f, 1e9f}, b{-1e9f, -1e9f};
  const auto pon = [&](ps2::V3 v) {
    const float y = std::max(0.f, v.y * f.esc);
    const ImVec2 q{v.x * co + v.z * se + f.pos.x + y * .30f, -v.x * se + v.z * co + f.pos.z - y * .34f};
    a = {std::min(a.x, q.x), std::min(a.y, q.y)}, b = {std::max(b.x, q.x), std::max(b.y, q.y)};
    p.push_back(q);
  };
  for (const auto& t : malla.tris) {
    for (const auto& v : t.p) pon(v);
    pon({(t.p[0].x + t.p[1].x + t.p[2].x) / 3, (t.p[0].y + t.p[1].y + t.p[2].y) / 3, (t.p[0].z + t.p[1].z + t.p[2].z) / 3});
  }
  if (p.empty()) return;
  const float lado = std::max(b.x - a.x, b.y - a.y) / float(N - 5);
  if (!(lado > 0)) return;
  float r[N][N] = {}, s[N][N] = {};
  for (const auto& q : p) r[std::clamp(int((q.y - a.y) / lado) + 2, 0, N - 1)][std::clamp(int((q.x - a.x) / lado) + 2, 0, N - 1)] = 1;
  for (int j = 1; j < N - 1; ++j)
    for (int i = 1; i < N - 1; ++i) {
      float x = 0;
      for (int v = -1; v <= 1; ++v)
        for (int u = -1; u <= 1; ++u) x += r[j + v][i + u] * (u && v ? 1.f : u || v ? 2.f : 4.f);
      s[j][i] = std::min(1.f, x / 11.f);
    }
  ImVec2 v[N][N];
  bool bien[N][N];
  float k;
  for (int j = 0; j < N; ++j)
    for (int i = 0; i < N; ++i)
      bien[j][i] = cam.P({a.x + (float(i) - 1.5f) * lado, f.pos.y + .05f, a.y + (float(j) - 1.5f) * lado}, v[j][i], k);
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  for (int j = 0; j + 1 < N; ++j)
    for (int i = 0; i + 1 < N; ++i) {
      const float e[4] = {s[j][i], s[j][i + 1], s[j + 1][i + 1], s[j + 1][i]};
      if (e[0] + e[1] + e[2] + e[3] <= 0 || !bien[j][i] || !bien[j][i + 1] || !bien[j + 1][i + 1] || !bien[j + 1][i]) continue;
      const ImVec2 q[4] = {v[j][i], v[j][i + 1], v[j + 1][i + 1], v[j + 1][i]};
      dl->PrimReserve(6, 4);
      const auto n = ImDrawIdx(dl->_VtxCurrentIdx);
      for (int x : {0, 1, 2, 0, 2, 3}) dl->PrimWriteIdx(ImDrawIdx(n + x));
      for (int x = 0; x < 4; ++x) dl->PrimWriteVtx(q[x], uv, IM_COL32(0, 0, 0, int(e[x] * 120)));
    }
}

void Tenir(ImDrawList* dl, int n0, const ImVec4& t) {
  if (t.x == 1 && t.y == 1 && t.z == 1) return;
  for (int i = n0; i < dl->VtxBuffer.Size; ++i) {
    auto& q = dl->VtxBuffer[i].col;
    const auto por = [&](int d, float x) { return ImU32(std::min(255.f, float((q >> d) & 255) * x)) << d; };
    q = (q & IM_COL32_A_MASK) | por(IM_COL32_R_SHIFT, t.x) | por(IM_COL32_G_SHIFT, t.y) | por(IM_COL32_B_SHIFT, t.z);
  }
}

// Disco que va del color `dentro` al color `fuera`, sin escalones.
void Halo(ImDrawList* dl, ImVec2 o, float r, ImVec4 dentro, ImVec4 fuera) {
  constexpr int N = 64;
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  dl->PrimReserve(N * 3, N + 1);
  const auto n = ImDrawIdx(dl->_VtxCurrentIdx);
  for (int i = 0; i < N; ++i) dl->PrimWriteIdx(n), dl->PrimWriteIdx(ImDrawIdx(n + 1 + i)), dl->PrimWriteIdx(ImDrawIdx(n + 1 + (i + 1) % N));
  dl->PrimWriteVtx(o, uv, ImGui::ColorConvertFloat4ToU32(dentro));
  for (int i = 0; i < N; ++i) {
    const float a = 6.2831853f * float(i) / N;
    dl->PrimWriteVtx({o.x + std::cos(a) * r, o.y + std::sin(a) * r}, uv, ImGui::ColorConvertFloat4ToU32(fuera));
  }
}

void PintarBolas(ImDrawList* dl, const ps2::Camara& cam, const Dato& d, bool delante, float t) {
  namespace S = dbz3::ingame::style;
  for (const auto& b : d.bolas) {
    ImVec2 o;
    float k;
    if (b.delante != delante || !cam.P(b.pos, o, k)) continue;
    const ImVec4 c = b.color, nada{c.x, c.y, c.z, 0};
    const float r = b.r * k * (1 + (b.dragon ? 0.f : .02f * std::sin(t * 9)));
    Halo(dl, o, r * 2.2f, {c.x, c.y, c.z, c.w * (b.dragon ? .45f : .9f)}, nada);
    if (b.dragon) {  // Bola de Dragón: la pieza del propio juego
      if (const S::Pic p = S::Img("bolas_dragon")) {
        const float u = 8.5f + 60.f * float(b.dragon - 1);  // las siete en fila, cada una con sus estrellas
        dl->AddImageRounded(p.tex, {o.x - r, o.y - r}, {o.x + r, o.y + r}, {u / p.w, 8.5f / p.h}, {(u + 42.5f) / p.w, 52 / p.h}, IM_COL32(255, 255, 255, int(255 * Visible())), r);  // redonda: sin la sombra cuadrada de la pieza
      }
      continue;
    }
    dl->AddCircleFilled(o, r, ImGui::ColorConvertFloat4ToU32({c.x, c.y, c.z, c.w * .75f}), 96);
    Halo(dl, o, r, {1, 1, 1, 1}, {1, 1, 1, .08f});
  }
}

ps2::Camara Mirar(const Dato& d, float t, ImVec2 p0, ImVec2 p1) {
  const float s = .5f - .5f * std::cos(3.14159265f * t / d.dura);  // va y vuelve: nunca se para en seco
  const auto mez = [&](const ps2::V3& a, const ps2::V3& b) { return ps2::V3{a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s}; };
  const auto o = mez(d.ojo[0], d.ojo[1]), m = mez(d.mira[0], d.mira[1]);
  ps2::V3 f{m.x - o.x, m.y - o.y, m.z - o.z};
  const float l = std::max(1e-3f, std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z));
  f = {f.x / l, f.y / l, f.z / l};
  const float h = std::max(1e-3f, std::hypot(f.x, f.z));
  const ps2::V3 r{-f.z / h, 0, f.x / h}, u{r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x};
  const auto por = [&](const ps2::V3& a) { return a.x * o.x + a.y * o.y + a.z * o.z; };
  ps2::Camara c;
  c.ok = true;
  c.fov = d.fov * 3.14159265f / 180;
  c.h = {(p1.x - p0.x) * .5f, (p1.y - p0.y) * .5f};
  c.c = {(p0.x + p1.x) * .5f, (p0.y + p1.y) * .5f};
  c.foco_x = c.foco_y = (p1.y - p0.y) * .5f;
  const float v[16] = {r.x, u.x, -f.x, 0, r.y, u.y, -f.y, 0, r.z, u.z, -f.z, 0, -por(r), -por(u), por(f), 1};
  std::copy(std::begin(v), std::end(v), c.m);
  return c;
}

// Todo lo pintado desde `c0` deja libre el hueco: el texto nativo se ve por él. Las copias de una orden van seguidas
// para que heroe_tandas siga juntando las que comparten vértices.
// `cajas`: orden desde la que vale cada una y lo que ocupa en pantalla; las franjas que no toca no se repiten.
void Agujero(ImDrawList* dl, int c0, ImVec2 h0, ImVec2 h1, const std::vector<std::pair<int, ImVec4>>& cajas) {
  static std::vector<ImDrawCmd> nuevas;
  nuevas.clear();
  size_t n = 0;
  for (int i = c0; i < dl->CmdBuffer.Size; ++i) {
    const ImDrawCmd& c = dl->CmdBuffer[i];
    if (!c.ElemCount && !c.UserCallback) continue;
    while (n + 1 < cajas.size() && cajas[n + 1].first <= i) ++n;
    ImVec4 r = c.ClipRect;
    if (!cajas.empty() && cajas[n].first <= i) {
      const auto& b = cajas[n].second;
      r = {std::max(r.x, b.x), std::max(r.y, b.y), std::min(r.z, b.z), std::min(r.w, b.w)};
    }
    const ImVec4 v[4] = {{r.x, r.y, r.z, h0.y}, {r.x, h1.y, r.z, r.w}, {r.x, h0.y, h0.x, h1.y}, {h1.x, h0.y, r.z, h1.y}};
    for (ImVec4 q : v) {
      q = {std::max(q.x, r.x), std::max(q.y, r.y), std::min(q.z, r.z), std::min(q.w, r.w)};
      if (q.x >= q.z || q.y >= q.w) continue;
      nuevas.push_back(c), nuevas.back().ClipRect = q;
    }
  }
  dl->CmdBuffer.resize(c0);
  for (const auto& c : nuevas) dl->CmdBuffer.push_back(c);
  dl->AddDrawCmd();
}

double g_parte[4];  // ms acumulados: decorado, poses, sombras, figuras

void Pintar(ImDrawList* dl, float t) {
  auto reloj = std::chrono::steady_clock::now();
  const auto parte = [&](int i) {
    const auto a = std::chrono::steady_clock::now();
    g_parte[i] += std::chrono::duration<double, std::milli>(a - std::exchange(reloj, a)).count();
  };
  namespace S = dbz3::ingame::style;
  const auto& io = ImGui::GetIO();
  const S::Imagen g = S::GuestImage(io);
  static double pagina_de = -1;
  static int pagina = 0;
  if (const int n = campaigns::NarracionPagina(); std::exchange(pagina_de, g_desde) != g_desde) g_pagina_t = 0, pagina = n;
  else if (std::exchange(pagina, n) != n) g_pagina_t = t;
  const float s = (g.p1.y - g.p0.y) / 1080, x0 = (g.p0.x + g.p1.x) * .5f - 960 * s;
  auto cam = Mirar(g_dato, t, g.p0, g.p1);
  heroe::tandas::Preparar(dl);
  dl->PushClipRect(g.p0, g.p1, false);
  dl->AddDrawCmd();
  const int c0 = dl->CmdBuffer.Size - 1;
  dl->AddRectFilled(g.p0, g.p1, IM_COL32_BLACK);
  static ps2::Escena escena;
  int n0 = dl->VtxBuffer.Size;
  {
    auto& e = g_modelos.at("e:" + g_actual.clave);
    ps2::Escena::Entorno entorno;
    entorno.sin_luz = true;
    escena.Empezar();
    escena.PonerCine(cam, e.sk.malla, e.sk.tx, nullptr, entorno);
    const auto flags = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;  // sin suavizar: las juntas del decorado dejarían rayas
    escena.Pintar(dl);
    dl->Flags = flags;
    Tenir(dl, n0, g_dato.tinte);
  }
  parte(0);
  // Figuras de lejos a cerca, cada una con su contorno. Las sombras van antes que todas.
  struct Puesta { const FigDato* f; const ps2::Malla* m; const std::vector<ps2::Tex>* tx; const std::vector<std::vector<std::pair<float, int>>>* rampa; float alto, z; };
  static std::vector<ps2::Malla> copias;  // el mismo modelo dos veces en escena, o el héroe
  copias.resize(g_dato.fig.size());
  // Cada figura se posa un fotograma sí y otro no, por turnos; la cámara va siempre a la cadencia completa.
  static double escena_de = -1;
  const bool nueva = std::exchange(escena_de, g_desde) != g_desde;
  std::vector<Puesta> v;
  for (size_t i = 0; i < g_dato.fig.size(); ++i) {
    const auto& f = g_dato.fig[i];
    Puesta p{&f, nullptr, nullptr, nullptr, 0, 0};
    if (f.fid < 0) {
      Heroe h;
      if (!heroe_ui::FiguraHeroe(f.clip, t, h)) continue;
      copias[i].tris = h.malla->tris;
      p.m = &copias[i], p.tx = h.tx, p.rampa = h.rampa, p.alto = h.alto;
    } else {
      const auto it = g_modelos.find("f:" + std::to_string(f.fid));
      if (it == g_modelos.end() || !it->second.tex_listas) continue;
      auto& m = it->second;
      if (nueva || copias[i].tris.size() != m.sk.posada.tris.size() || (ImGui::GetFrameCount() + int(i)) % 2 == 0) {
        Posar(m, f, t, int(i));
        copias[i].tris = m.sk.posada.tris;
      }
      p.m = &copias[i], p.tx = &m.sk.tx, p.rampa = &m.sk.rampa, p.alto = m.sk.alto;
    }
    p.z = cam.m[2] * f.pos.x + cam.m[6] * f.pos.y + cam.m[10] * f.pos.z;
    v.push_back(p);
  }
  parte(1);
  // Bola cargada por una figura: justo encima de sus manos, mida lo que mida.
  for (auto& b : g_dato.bolas)
    for (const auto& p : v)
      if (b.manos >= 0 && p.f == &g_dato.fig[size_t(b.manos) % g_dato.fig.size()]) {
        float y = 0;
        for (const auto& q : p.m->tris) y = std::max({y, q.p[0].y, q.p[1].y, q.p[2].y});
        b.pos = {p.f->pos.x, p.f->pos.y + y * p.f->esc + b.r, p.f->pos.z};
      }
  std::sort(v.begin(), v.end(), [](const Puesta& a, const Puesta& b) { return a.z < b.z; });
  for (const auto& p : v) Sombra(dl, cam, *p.m, *p.f);
  PintarBolas(dl, cam, g_dato, false, t);
  parte(2);
  static std::vector<std::pair<int, ImVec4>> cajas;
  cajas.clear();
  static const ps2::LuzCombate luz{{-.57735f, .57735f, .57735f}, 0.f};  // la del combate
  for (const auto& p : v) {
    ps2::Escena::Toon toon;
    toon.borde = p.alto * BordeFig(2);
    toon.rampa = p.rampa && !p.rampa->empty() ? p.rampa : nullptr;
    toon.agrupar = toon.borde_tex = true;
    escena.Empezar();
    ps2::PonerLuzCombate(&luz);
    escena.Poner(cam, *p.m, *p.tx, p.f->pos, p.f->giro, p.f->esc, toon);
    ps2::PonerLuzCombate(nullptr);
    n0 = dl->VtxBuffer.Size;
    dl->AddDrawCmd();
    const int c1 = dl->CmdBuffer.Size - 1;
    another_road::contorno::Pintar(escena, dl);
    ImVec4 b{1e9f, 1e9f, -1e9f, -1e9f};
    for (int i = n0; i < dl->VtxBuffer.Size; ++i) {
      const ImVec2 q = dl->VtxBuffer[i].pos;
      b = {std::min(b.x, q.x - 1), std::min(b.y, q.y - 1), std::max(b.z, q.x + 1), std::max(b.w, q.y + 1)};
    }
    cajas.push_back({c1, b});
    Tenir(dl, n0, g_dato.tinte_fig);
  }
  dl->AddDrawCmd();
  cajas.push_back({dl->CmdBuffer.Size - 1, {-1e9f, -1e9f, 1e9f, 1e9f}});
  PintarBolas(dl, cam, g_dato, true, t);
  parte(3);
  if (g_dato.velo.w > 0) dl->AddRectFilled(g.p0, g.p1, ImGui::ColorConvertFloat4ToU32(g_dato.velo));
  dl->PopClipRect();
  // Cuadro de texto nativo de la narración (banda_ancha de campana.py), medido a 1080p.
  Agujero(dl, c0, {x0 + 68 * s, g.p0.y + 804 * s}, {x0 + 1852 * s, g.p0.y + 1012 * s}, cajas);
  // Al entrar, el cuadro nativo tarda en salir y por el hueco asomaría el mapa: se tapa en negro, que es de donde él sale.
  // Con dos narraciones seguidas el de la anterior aún cuenta como visible un instante: de ahí los 0,3 s primeros.
  static double tapa_de = -1;
  static float tapa = 1, tapa_t = 0;
  if (std::exchange(tapa_de, g_desde) != g_desde) tapa = 1, tapa_t = t, g_entro = 0;
  const float dt = t - std::exchange(tapa_t, t);
  const bool ver = (t > .3f && campaigns::NarracionConCuadro()) || t > 5;  // 5 s: por si no llegara a salir
  tapa = std::clamp(tapa + (ver ? -dt : dt) / .3f, 0.f, 1.f);
  if (g_entro < 1) {   // la escena entra con su cuadro, no antes
    g_entro = std::max(g_entro, 1 - tapa);
    dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 0, 0, int(255 * (1 - g_entro))));
  } else if (tapa > 0)
    dl->AddRectFilled({x0 + 68 * s, g.p0.y + 804 * s}, {x0 + 1852 * s, g.p0.y + 1012 * s}, IM_COL32(0, 0, 0, int(255 * tapa)));
}
}  // namespace

void Pedir(uint32_t contenedor, uint32_t entrada) {
  namespace fs = std::filesystem;
  std::error_code ec;
  Pedida p;
  std::vector<std::string> todas;
  for (const auto& d : fs::directory_iterator(dbz3::ModsRoot(), ec)) {
    if (!ConEscenas(d.path().filename().string())) continue;
    std::ifstream in(d.path() / "escenas3d.txt");  // contenedor entrada clave título
    std::vector<std::string> suyas;
    bool aqui = false;
    for (std::string l; std::getline(in, l);) {
      std::istringstream s(l);
      uint32_t c = 0, e = 0;
      std::string clave, titulo;
      if (!(s >> c >> e >> clave)) continue;
      std::getline(s >> std::ws, titulo);
      if (!titulo.empty() && titulo.back() == '\r') titulo.pop_back();
      suyas.push_back(clave);
      if (c != contenedor) continue;
      aqui = true;
      if (e == entrada) p = {clave, titulo};
    }
    if (aqui) todas = std::move(suyas);
  }
  std::lock_guard lk(g_mu);
  g_pedida = std::move(p), g_nueva = true;
  if (!todas.empty()) g_historia = std::move(todas);
}

void Adelantar() {
  g_menu = ImGui::GetFrameCount();
  static bool hecho = false;
  if (std::exchange(hecho, true)) return;
  std::error_code ec;
  std::vector<std::string> claves;
  for (const auto& d : std::filesystem::directory_iterator(dbz3::ModsRoot(), ec)) {
    if (!d.path().filename().string().starts_with("historia_heroe_")) continue;
    std::ifstream in(d.path() / "escenas3d.txt");
    for (std::string l; std::getline(in, l);) {
      std::istringstream s(l);
      uint32_t c = 0, e = 0;
      std::string clave;
      if (s >> c >> e >> clave) claves.push_back(clave);
    }
    if (!claves.empty()) break;  // las tres historias usan las mismas
  }
  for (auto it = claves.rbegin(); it != claves.rend(); ++it)  // las primeras sagas van al final del archivo
    if (Dato d; LeerDato(*it, d))
      for (auto& id : Piezas(*it, d)) g_cola.push_back(std::move(id));
}

std::shared_ptr<const NatEscena> Nativa() { std::lock_guard lk(g_mu); return g_nativa; }
bool Propia() { return g_propia; }
float Visible() { return std::min({g_pintada ? g_entro : 1, vuelo_du::nativo::escena::Entrada(), campaigns::NarracionBrillo()}); }
void NativaEstado(int version, int estado) { if (version == g_nat_version) g_nat_estado = estado; }

const char* Titulo() { return g_pintada && !g_actual.titulo.empty() ? g_actual.titulo.c_str() : nullptr; }

// Miniaturas del catálogo What-If: cada una se monta una vez con el mismo dibujo que la narración y luego se repite tal cual.

static void PintarMini(Mini& m, const std::string& clave) {
  auto* dl = m.dl;
  dl->_ResetForNewFrame();
  dl->Flags |= ImDrawListFlags_AllowVtxOffset;
  dl->PushTexture(ImGui::GetIO().Fonts->TexRef);
  dl->PushClipRect(m.p0, m.p1, false);
  const auto cam = Mirar(m.d, 0, m.p0, m.p1);
  static ps2::Escena escena;
  int n0 = dl->VtxBuffer.Size;
  auto& e = g_modelos.at("e:" + clave);
  ps2::Escena::Entorno entorno;
  entorno.sin_luz = true;
  escena.Empezar();
  escena.PonerCine(cam, e.sk.malla, e.sk.tx, nullptr, entorno);
  const auto flags = dl->Flags;
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  escena.Pintar(dl);
  dl->Flags = flags;
  Tenir(dl, n0, m.d.tinte);
  std::vector<std::pair<const FigDato*, Modelo*>> v;
  for (const auto& f : m.d.fig)
    if (const auto it = g_modelos.find("f:" + std::to_string(f.fid)); it != g_modelos.end() && it->second.tex_listas) v.push_back({&f, &it->second});
  const auto z = [&](const FigDato* f) { return cam.m[2] * f->pos.x + cam.m[6] * f->pos.y + cam.m[10] * f->pos.z; };
  std::sort(v.begin(), v.end(), [&](const auto& a, const auto& b) { return z(a.first) < z(b.first); });
  PintarBolas(dl, cam, m.d, false, 0);
  static const ps2::LuzCombate luz{{-.57735f, .57735f, .57735f}, 0.f};
  for (const auto& [f, mod] : v) {
    Posar(*mod, *f, 60.f, 0);   // ya en su pose
    Sombra(dl, cam, mod->sk.posada, *f);
    ps2::Escena::Toon toon;
    toon.borde = mod->sk.alto * BordeFig(2);
    toon.rampa = mod->sk.rampa.empty() ? nullptr : &mod->sk.rampa;
    toon.agrupar = toon.borde_tex = true;
    escena.Empezar();
    ps2::PonerLuzCombate(&luz);
    escena.Poner(cam, mod->sk.posada, mod->sk.tx, f->pos, f->giro, f->esc, toon);
    ps2::PonerLuzCombate(nullptr);
    n0 = dl->VtxBuffer.Size;
    dl->AddDrawCmd();
    another_road::contorno::Pintar(escena, dl);
    Tenir(dl, n0, m.d.tinte_fig);
  }
  PintarBolas(dl, cam, m.d, true, 0);
  if (m.d.velo.w > 0) dl->AddRectFilled(m.p0, m.p1, ImGui::ColorConvertFloat4ToU32(m.d.velo));
}

// Copia de una lista ya montada, corrida `c`; cada orden conserva su origen de vértices.
static void Repetir(ImDrawList* dl, const ImDrawList& o, ImVec2 c) {
  const ImVec2 r0 = dl->GetClipRectMin(), r1 = dl->GetClipRectMax();
  const int v0 = dl->VtxBuffer.Size, i0 = dl->IdxBuffer.Size;
  dl->VtxBuffer.resize(v0 + o.VtxBuffer.Size), dl->IdxBuffer.resize(i0 + o.IdxBuffer.Size);
  for (int i = 0; i < o.VtxBuffer.Size; ++i) {
    auto q = o.VtxBuffer[i];
    q.pos.x += c.x, q.pos.y += c.y;
    dl->VtxBuffer[v0 + i] = q;
  }
  std::copy(o.IdxBuffer.begin(), o.IdxBuffer.end(), dl->IdxBuffer.begin() + i0);
  for (ImDrawCmd q : o.CmdBuffer) {
    q.ClipRect = {std::max(q.ClipRect.x + c.x, r0.x), std::max(q.ClipRect.y + c.y, r0.y), std::min(q.ClipRect.z + c.x, r1.x), std::min(q.ClipRect.w + c.y, r1.y)};
    if (!q.ElemCount || q.ClipRect.x >= q.ClipRect.z || q.ClipRect.y >= q.ClipRect.w) continue;
    q.VtxOffset += unsigned(v0), q.IdxOffset += unsigned(i0);
    dl->CmdBuffer.push_back(q);
  }
  dl->_CmdHeader.VtxOffset = unsigned(dl->VtxBuffer.Size), dl->_VtxCurrentIdx = 0;
  dl->_VtxWritePtr = dl->VtxBuffer.Data + dl->VtxBuffer.Size, dl->_IdxWritePtr = dl->IdxBuffer.Data + dl->IdxBuffer.Size;
  dl->AddDrawCmd();
}

static Mini* MiniLista(const std::string& clave) {
  if (clave.empty()) return nullptr;
  auto [it, nueva] = g_minis.try_emplace(clave);
  Mini& m = it->second;
  if (nueva) {
    m.hay = LeerDato(clave, m.d), m.desde = ImGui::GetTime();
    if (!m.hay) REXLOG_WARN("dbz3 escena3d: la miniatura {} no tiene escena", clave);
  }
  if (!m.hay) return nullptr;
  bool todo = true;   // Listo también rehace las texturas si cambió el dibujante
  for (const auto& id : Piezas(clave, m.d))
    if (const int l = Listo(id); l == 0 || (l < 0 && id[0] == 'e')) todo = false;
  if (todo && !m.avisada) {
    m.avisada = true;
    REXLOG_INFO("dbz3 escena3d: miniatura {} lista en {:.2f} s desde que se pidio", clave, ImGui::GetTime() - m.desde);
  }
  return todo ? &m : nullptr;
}
void CargarMiniatura(const std::string& clave) { Latido(), MiniLista(clave); }   // en la rueda no corre Cuadro: aqui se recoge lo cargado

bool Miniatura(ImDrawList* dl, const std::string& clave, ImVec2 p0, ImVec2 p1) {
  Mini* lista = MiniLista(clave);
  if (!lista) return false;
  Mini& m = *lista;
  const double ahora = ImGui::GetTime();
  const bool talla = m.dl && std::abs(p1.x - p0.x - m.p1.x + m.p0.x) < .5f && std::abs(p1.y - p0.y - m.p1.y + m.p0.y) < .5f;
  static void* de = nullptr;
  if (void* d = dbz3::launcher::PreviewDrawer(); std::exchange(de, d) != d)
    for (auto& [k, x] : g_minis) if (x.dl) IM_DELETE(x.dl), x.dl = nullptr;
  if (!talla || !m.dl) {
    if (!m.dl) m.dl = IM_NEW(ImDrawList)(ImGui::GetDrawListSharedData());
    m.p0 = p0, m.p1 = p1;
    PintarMini(m, clave);
    REXLOG_INFO("dbz3 escena3d: miniatura {} en {:.2f} s, {} vertices", clave, ahora - m.desde, m.dl->VtxBuffer.Size);
  }
  heroe::tandas::Preparar(dl);
  Repetir(dl, *m.dl, {p0.x - m.p0.x, p0.y - m.p0.y});
  return true;
}

void SoltarMiniaturas() {
  if (g_minis.empty()) return;
  for (auto& [clave, m] : g_minis) if (m.dl) IM_DELETE(m.dl);
  g_minis.clear();
  if (g_actual.clave.empty()) SoltarModelos();
}

// Prueba (DBZ3_TEST_ESCENA3D): la escena se ve también fuera de la narración, sobre cualquier menú.
static bool ALaVista() { static const bool prueba = std::getenv("DBZ3_TEST_ESCENA3D") != nullptr; return prueba || campaigns::NarracionAncha(); }

void Cuadro(ImDrawList* dl) {
  g_pintada = false;
  const int cuadro = ImGui::GetFrameCount();
  const double ahora = ImGui::GetTime();
  {
    std::lock_guard lk(g_mu);
    if (g_nueva && (!g_pedida.clave.empty() || !ALaVista())) {
      g_nueva = false;
      if (g_pedida.clave != g_actual.clave) SoltarModelos();
      g_actual = g_pedida, g_desde = -1, g_pedido_t = ahora;
      if (!g_actual.clave.empty() && !LeerDato(g_actual.clave, g_dato)) g_actual = {};
      Publicar(g_actual.clave, g_actual.clave.empty() ? Dato{} : g_dato);
      for (const auto& clave : g_historia)
        if (Dato d; LeerDato(clave, d))
          for (auto& id : Piezas(clave, d)) g_cola.push_back(std::move(id));
      g_historia.clear();
    }
  }
  // Prueba: el archivo de DBZ3_TEST_ESCENA3D dice qué clave se dibuja; al cambiar él, se relee todo.
  if (static const char* prueba = std::getenv("DBZ3_TEST_ESCENA3D"); prueba && cuadro % 30 == 0) {
    static std::filesystem::file_time_type antes{};
    std::error_code ec;
    if (const auto f = std::filesystem::last_write_time(prueba, ec); !ec && f != antes && ALaVista()) {
      antes = f;
      Pedida p;
      std::ifstream in(prueba);  // clave y, si se quiere, título
      in >> p.clave, std::getline(in >> std::ws, p.titulo);
      if (Dato d; LeerDato(p.clave, d)) {
        SoltarModelos(), g_fallo.clear(), g_dato = d, g_actual = p, g_desde = -1, g_pedido_t = ahora;
        std::lock_guard lk(g_mu);
        Publicar(p.clave, d);
      }
    }
  }
  Latido();
  if (g_actual.clave.empty()) return;
  const bool vista = dl && ALaVista();
  if (vista) g_visto = cuadro;
  else if (g_desde >= 0 && cuadro - g_visto > 120) {  // la narración terminó: se suelta todo
    SoltarModelos(), g_actual = {}, g_desde = -1;
    std::lock_guard lk(g_mu);
    Publicar({}, {});
    return;
  }
  if (std::shared_ptr<const NatEscena> n = Nativa(); n && g_nat_estado >= 0) {  // la dibuja el juego
    if (!vista || g_nat_estado != 1) return;
    g_desde = g_desde < 0 ? ahora : g_desde, g_pintada = true;
    if (g_dato.bolas.empty()) return;   // las bolas, encima de lo que ha pintado el juego y con su misma cámara
    const auto g = dbz3::ingame::style::GuestImage(ImGui::GetIO());
    const float t = float(ahora - g_desde);
    Dato d = g_dato;
    for (auto& b : d.bolas) b.color.w *= Visible();
    dl->PushClipRect(g.p0, g.p1, false);
    for (const bool delante : {false, true}) PintarBolas(dl, Mirar(d, t, g.p0, g.p1), d, delante, t);
    dl->PopClipRect();
    return;
  }
  bool todo = true;
  for (const auto& id : Piezas(g_actual.clave, g_dato)) todo &= Listo(id) != 0;
  if (Heroe h; std::any_of(g_dato.fig.begin(), g_dato.fig.end(), [](const auto& f) { return f.fid < 0; })) heroe_ui::FiguraHeroe(0, 0, h);
  if (!vista) return;
  if (g_vista_t < g_pedido_t) g_vista_t = ahora;
  if (g_desde < 0) {
    if (vuelo_du::nativo::escena::Fija()) return;   // ya está puesta la imagen de siempre
    // Sin decorado no hay escena: queda la imagen del propio escenario. A las figuras se las espera un poco.
    if (Listo("e:" + g_actual.clave) != 1 || (!todo && ahora - g_pedido_t < 12)) return;
    g_desde = ahora;
    REXLOG_INFO("dbz3 escena3d: {} a la vista, {:.2f} s desde que se pidio, {:.2f} s de espera a la vista, {} modelos", g_actual.clave, ahora - g_pedido_t, ahora - g_vista_t, g_modelos.size());
  }
  if (Listo("e:" + g_actual.clave) != 1) return;
  const auto t0 = std::chrono::steady_clock::now();
  const int v0 = dl->VtxBuffer.Size;
  Pintar(dl, float(ahora - g_desde));
  g_pintada = g_propia = true;
  static double suma = 0;
  static int n = 0;
  suma += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (++n == 120) {
    REXLOG_INFO("dbz3 escena3d: {} {:.2f} ms por fotograma (decorado {:.1f}, poses {:.1f}, sombras {:.1f}, figuras {:.1f}), {} vertices, {} ordenes, {:.0f} fps", g_actual.clave,
                suma / n, g_parte[0] / n, g_parte[1] / n, g_parte[2] / n, g_parte[3] / n, dl->VtxBuffer.Size - v0, dl->CmdBuffer.Size, ImGui::GetIO().Framerate);
    suma = 0, n = 0, std::fill(std::begin(g_parte), std::end(g_parte), 0.);
  }
}
}  // namespace dbz3::heroe_escena3d
