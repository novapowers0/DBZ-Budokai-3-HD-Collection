// SPDX-License-Identifier: MIT
// Incluido en pasarela_nave.cpp tras PosarFiguraLista. Ver charla3d.h.
namespace {
namespace charla = dbz3::another_road::charla3d;
// Claves de caché privadas. Nunca son índices de AFS ni comparten la malla 394/395.
constexpr int kCharlaTrunks = 100394;
struct FigCharla {
  SkB3 sk;
  Tk tk;
  std::vector<uint8_t> arriba;  // cuelga del torso: toma el gesto; el resto, siempre el reposo
  std::vector<uint8_t> testa;   // la cabeza y lo que cuelga de ella
  int cabeza = -1, reposo = 0;  // reposo: clip en bucle
  int calma = -1;  // clip cuyo final presta los brazos si la guardia propia tapa la cara
  float techo = 0, base = 0, ojos = 0, rumbo = 0;  // en reposo: coronilla, cintura, altura de la vista y giro de la cabeza
  ps2::V3 centro{};             // cabeza en reposo
  ps2::M34 inv_cabeza;          // giro inverso de la cabeza en la pose de montaje
  bool ok = false;
  unsigned generacion = 0;
  int visto = 0;
  std::vector<unsigned char> tex_usada;   // CIERRE50-V1: 1 si la malla usa esa textura
  size_t tex_siguiente = 0;
};
struct PlazaCharla {
  charla::Vista v;
  int fid = -1, cuadro = -10, linea = -2;
  double desde = 0, gesto_t = 0;
  float giro = 0, cx = 0, peso = 0;
  int clip = 0;
  float cambio = 0;  // > 0: segundos que faltan del relevo de figura
  bool nuevo = true;
  int pedido = -2;      // último modelo pedido y desde cuándo se espera
  double espera = 0;
};
std::map<int, FigCharla> g_charla;  // sólo hilo de dibujo, como todo lo de abajo
struct TareaCharla { int fid; bool memoria; std::future<FigCharla> f; };
std::vector<TareaCharla> g_charla_tareas;
std::vector<int> g_charla_cola;        // adelantos a disco, de uno en uno
std::set<int> g_charla_disco, g_charla_fallo, g_charla_mod;
PlazaCharla g_charla_plaza[3];

std::filesystem::path RutaCharla(const char* pre, int fid, const char* ext) {
  return RutaSk(fid).parent_path().parent_path() / "another_road" / "charla2" / (pre + std::to_string(fid) + ext);
}

// Pose del cuadro: el cuerpo en reposo y, de cintura para arriba, el gesto con su peso.
void EjesCharla(const FigCharla& f, float t, int clip, float tg, float peso, std::vector<ps2::M34>& w) {
  const auto marco = [&](int k, float tt) {
    const auto& c = f.tk.clip[k];
    const uint32_t q = uint32_t(std::max(tt, 0.f) * 60.f);
    return c.m.data() + size_t(c.bucle ? q % c.cuadros : std::min(q, c.cuadros - 1)) * f.tk.nb;
  };
  const auto* a = marco(f.reposo, t);
  const auto* b = peso > 0 && f.tk.clip[clip].cuadros ? marco(clip, tg) : nullptr;
  const auto* q = f.calma >= 0 ? marco(f.calma, 1e4f) : nullptr;
  w.resize(f.tk.nb);
  for (size_t i = 0; i < w.size(); ++i) {
    // Las alas de Cell y de los Cell Jr. no traen giro en ningún clip (todo ceros): van con el de reposo del modelo.
    const auto& r = a[i].m;
    const bool mudo = std::abs(r[0]) + std::abs(r[1]) + std::abs(r[2]) + std::abs(r[4]) + std::abs(r[5]) + std::abs(r[6]) < .01f;
    ps2::M34 l = mudo ? f.sk.esq.local[i] : q && f.arriba[i] ? MezclaM34(a[i], q[i], .85f) : a[i];
    if (!mudo && b && f.arriba[i]) l = MezclaM34(l, b[i], peso);
    w[i] = f.sk.esq.padre[i] >= 0 ? w[size_t(f.sk.esq.padre[i])] * l : l;
  }
  // Muchas guardias, y casi todos los golpes recibidos, clavan la vista en el suelo, y alguna en el cielo: aquí hay alguien delante.
  if (f.cabeza < 0 || f.testa.size() != w.size()) return;
  const auto& c = w[size_t(f.cabeza)];
  const auto d = c.gira(f.inv_cabeza.gira({0, 0, 1}));
  const float h = std::hypot(d.x, d.z);
  const float alza = std::atan2(d.y, h), sube = std::clamp(-.1f - alza, 0.f, 1.2f) - std::clamp(alza - .2f, 0.f, 1.2f);
  if (h < .2f || std::abs(sube) < .001f) return;
  const float x = -d.z / h, z = d.x / h, co = std::cos(sube), se = std::sin(sube), un = 1.f - co;
  ps2::M34 g;
  g.m[0] = co + x * x * un, g.m[1] = -z * se, g.m[2] = x * z * un;
  g.m[4] = z * se, g.m[5] = co, g.m[6] = -x * se;
  g.m[8] = x * z * un, g.m[9] = x * se, g.m[10] = co + z * z * un;
  g.m[3] = g.m[7] = g.m[11] = 0;
  const auto o = g.gira({c.m[3], c.m[7], c.m[11]});
  g.m[3] = c.m[3] - o.x, g.m[7] = c.m[7] - o.y, g.m[11] = c.m[11] - o.z;
  for (size_t i = 0; i < w.size(); ++i)
    if (f.testa[i]) w[i] = g * w[i];
}
// Rumbo de la cabeza: a dónde apunta lo que en la pose de montaje miraba a +z.
float RumboCharla(const FigCharla& f, const std::vector<ps2::M34>& w) {
  if (f.cabeza < 0) return 0;
  const auto d = w[size_t(f.cabeza)].gira(f.inv_cabeza.gira({0, 0, 1}));
  return std::hypot(d.x, d.z) > .2f ? std::atan2(d.x, d.z) : 0.f;
}

// Parte de la cara (0-1) que tapan brazos y manos, en la peor de las dos miradas.
float CaraTapada(const FigCharla& f, const std::vector<ps2::M34>& w) {
  if (f.cabeza < 0) return 0;
  const auto& c = w[size_t(f.cabeza)];
  const auto d = c.gira(f.inv_cabeza.gira({0, 0, 1})), u = c.gira(f.inv_cabeza.gira({0, 1, 0}));
  const float r = f.sk.alto * .05f;
  const ps2::V3 o{c.m[3] + r * (d.x + .6f * u.x), c.m[7] + r * (d.y + .6f * u.y), c.m[11] + r * (d.z + .6f * u.z)};
  int peor = 0;
  for (const bool derecha : {false, true}) {
    const float g = charla::Mirada(derecha, true) - RumboCharla(f, w), co = std::cos(g), se = std::sin(g);
    bool toca[49] = {};
    for (const auto& t : f.sk.malla.tris) {
      if (f.testa[t.hueso[0]] || f.testa[t.hueso[1]] || f.testa[t.hueso[2]]) continue;
      float x[3], y[3], z = 0;
      for (int k = 0; k < 3; ++k) {
        const auto p = w[t.hueso[k]].por(t.p[k]);
        x[k] = ((p.x - o.x) * co + (p.z - o.z) * se) / r, y[k] = (p.y - o.y) / r, z += (p.z - o.z) * co - (p.x - o.x) * se;
      }
      if (z <= 0) continue;
      for (int i = 0; i < 49; ++i) {
        const float a = float(i % 7) / 3 - 1, b = float(i / 7) / 3 - 1;
        if (toca[i] || a * a + b * b > 1.001f) continue;
        const auto lado = [&](int m, int n) { return (x[m] - a) * (y[n] - b) - (y[m] - b) * (x[n] - a); };
        const float e = lado(0, 1), h = lado(1, 2), s = lado(2, 0);
        toca[i] = std::abs(e + h + s) > 1e-5f && ((e >= 0 && h >= 0 && s >= 0) || (e <= 0 && h <= 0 && s <= 0));
      }
    }
    peor = std::max(peor, int(std::count(toca, toca + 49, true)));
  }
  return peor / 29.f;  // puntos de la rejilla dentro del círculo
}

// Las fusiones (IDs 64-77) no están en roster_db.json: su banco y sus bocas se leen de las tablas del juego.
std::wstring FichaFusion(int fid) {
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  if (!base) return {};
  std::wstring reserva;  // el mismo modelo puede ser forma de un ID y sobrar en otro
  for (uint32_t id = 64; id < 78; ++id) {
    const dbz3::GA c96 = dbz3::GA(0x8234ABB8) + 96u * id, c372 = dbz3::GA(0x82329CF0) + 372u * id;
    const uint32_t lista = REX_LOAD_U32(c96 + 8), bocas = REX_LOAD_U32(c96 + 12), serie = REX_LOAD_U32(c372);
    const uint32_t nm = std::clamp<uint32_t>(REX_LOAD_U8(c96 + 5), 1, 8), n = REX_LOAD_U8(c96 + 4) * nm;
    if (!lista || !serie || serie >= 100000) continue;
    for (uint32_t k = 0; k < std::min(n, 40u); ++k) {
      if (REX_LOAD_U32(lista + 12 * k) != uint32_t(fid)) continue;
      uint32_t banco = serie;
      bool exacta = false;
      for (uint32_t f = 0; f < 8 && f < REX_LOAD_U8(c96 + 7) && !exacta; ++f)
        if (REX_LOAD_U16(c96 + 16 + 8 * f) == id && REX_LOAD_U8(c96 + 18 + 8 * f) == k % nm) {
          exacta = true;
          if (const uint32_t b = REX_LOAD_U32(c372 + 4 * f); b && b < 100000) banco = b;
        }
      const uint32_t boca = bocas ? REX_LOAD_U32(bocas) : 0;
      auto ficha = L" --ficha " + std::to_wstring(id) + L"," + std::to_wstring(banco) + L"," + std::to_wstring(serie) + L"," +
                   std::to_wstring(boca < 100000 ? boca : 0);
      if (exacta) return ficha;
      if (reserva.empty()) reserva = std::move(ficha);
    }
  }
  return reserva;
}

// Hilo de trabajo: prepara el modelo en disco si falta y, si se pide, lo lee y lo mide. Sin tocar la GPU.
FigCharla TrabajarCharla(int fid, bool mod, bool memoria) {
  std::error_code ec;
  FigCharla f;
  const bool armadura = fid == kCharlaTrunks || fid == kCharlaTrunks + 1;
  const auto ruta = [=](const char* pre, const char* ext) {
    if (!armadura) return RutaCharla(pre, fid, ext);
    return dbz3::ModsRoot() / "ar_trunks20/charla" / (pre + std::to_string(fid - kCharlaTrunks) + ext);
  };
  const auto sk = ruta("sk_", ".sk"), tk = ruta("tk_", ".tk");
  if (armadura && (!std::filesystem::is_regular_file(sk, ec) || !std::filesystem::is_regular_file(tk, ec))) return f;
  std::filesystem::create_directories(tk.parent_path(), ec);
  if (mod) CaducarVueloMod(fid, sk, tk);
  if ((!std::filesystem::exists(tk, ec) || !std::filesystem::exists(sk, ec)) &&
      !CorrerVista("../vista_charla_ar.py", L"--fid " + std::to_wstring(fid) + L" --salida \"" + tk.parent_path().wstring() + L"\"" +
                                                  (mod ? std::wstring{} : FichaFusion(fid))))
    return f;
  if (!memoria) {
    f.ok = std::filesystem::exists(tk, ec) && std::filesystem::exists(sk, ec);
    return f;
  }
  f.sk = LeerSkCpu(sk);
  const size_t nb = f.sk.suf.size();
  if (!(f.sk.alto > 0) || !LeerTk(tk, f.tk) || f.tk.nb != nb || !f.tk.clip[0].cuadros) {
    if (!armadura) std::filesystem::remove(tk, ec);  // caché propia dañada: se rehace la próxima vez
    return f;
  }
  f.reposo = f.tk.clip[charla::Reposo].cuadros ? charla::Reposo : charla::Guardia;
  f.tk.clip[f.reposo].bucle = true;
  const auto hueso = [&](std::string_view n) { return int(std::find(f.sk.suf.begin(), f.sk.suf.end(), n) - f.sk.suf.begin()); };
  const int torso = hueso("STMC"), cintura = hueso("WAIST");
  int cab = hueso("HEAD");
  if (cab >= int(nb)) cab = hueso("NECK");
  auto& testa = f.testa;
  testa.assign(nb, 0);
  f.arriba.assign(nb, 0);
  for (size_t i = 0; i < nb; ++i) {
    const int p = f.sk.esq.padre[i];
    // Alas y capas siguen al torso: su movimiento propio va con el cuerpo entero del gesto.
    const bool tela = f.sk.suf[i].find("WING") != std::string::npos || f.sk.suf[i].find("MANT") != std::string::npos;
    f.arriba[i] = !tela && (int(i) == torso || (p >= 0 && f.arriba[size_t(p)]));
    testa[i] = int(i) == cab || (p >= 0 && testa[size_t(p)]);
  }
  std::vector<ps2::M34> w(nb);
  for (size_t i = 0; i < nb; ++i) {
    const int p = f.sk.esq.padre[i];
    w[i] = p >= 0 ? w[size_t(p)] * f.sk.reposo[i] : f.sk.reposo[i];
  }
  if (cab < int(nb)) {
    f.cabeza = cab;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) f.inv_cabeza.m[i * 4 + j] = w[size_t(cab)].m[j * 4 + i];
  }
  const float dura = f.tk.clip[f.reposo].cuadros / 60.f;
  EjesCharla(f, dura / 4, 0, 0, 0, w);
  if (const float propia = CaraTapada(f, w); propia > .3f)
    for (const int c : {charla::Victoria, charla::Entrada, charla::Entrada2}) {
      if (!f.tk.clip[c].cuadros) continue;
      f.calma = c;
      EjesCharla(f, dura / 4, 0, 0, 0, w);
      const float queda = CaraTapada(f, w);
      REXLOG_INFO("dbz3 AR charla: modelo {} con la cara tapada al {:.0f}%, brazos del clip {}: {:.0f}%", fid, propia * 100, c, queda * 100);
      if (queda < .12f) break;
      f.calma = -1;
    }
  // Medidas sobre cuatro cuadros del reposo: el vaivén no cambia el encuadre.
  float sx = 0, sz = 0;
  for (int k = 0; k < 4; ++k) {
    EjesCharla(f, dura * k / 4, 0, 0, 0, w);
    float alto = -1e9f, bajo = 1e9f;
    for (const auto& t : f.sk.malla.tris)
      for (int j = 0; j < 3; ++j) {
        const float y = w[t.hueso[j]].por(t.p[j]).y;
        bajo = std::min(bajo, y);
        if (cab >= int(nb) || testa[t.hueso[j]]) alto = std::max(alto, y);
      }
    f.techo += alto / 4;
    f.base += (cintura < int(nb) ? w[size_t(cintura)].m[7] : bajo + (alto - bajo) * .52f) / 4;
    const ps2::V3 c = f.cabeza >= 0 ? ps2::V3{w[size_t(cab)].m[3], w[size_t(cab)].m[7], w[size_t(cab)].m[11]} : ps2::V3{0, alto, 0};
    f.centro.x += c.x / 4, f.centro.y += c.y / 4, f.centro.z += c.z / 4;
    const float r = RumboCharla(f, w);
    sx += std::sin(r), sz += std::cos(r);
  }
  f.rumbo = std::atan2(sx, sz);
  f.ojos = f.centro.y;
  if (!(f.techo > f.base + 1)) return f;
  // Las piernas quedan bajo el encuadre: fuera de la malla no cuestan.
  const float corte = f.base - f.sk.alto * .14f;
  EjesCharla(f, 0, 0, 0, 0, w);
  std::erase_if(f.sk.malla.tris, [&](const ps2::Malla::Tri& t) {
    for (int j = 0; j < 3; ++j)
      if (f.arriba[t.hueso[j]] || w[t.hueso[j]].por(t.p[j]).y > corte) return false;
    return true;
  });
  f.sk.posada.tris = f.sk.malla.tris;
  f.ok = !f.sk.malla.tris.empty();
  return f;
}

// Una vez por fotograma: recoge lo terminado, lanza lo pendiente y suelta lo que ya no sale.
void LatidoCharla() {
  static int cuadro = -1;
  const int ahora = ImGui::GetFrameCount();
  if (cuadro == ahora) return;
  cuadro = ahora;
  bool adelanto = false;
  for (size_t i = 0; i < g_charla_tareas.size();) {
    auto& t = g_charla_tareas[i];
    if (t.f.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      adelanto |= !t.memoria;
      ++i;
      continue;
    }
    auto f = t.f.get();
    if (!f.ok) {
      g_charla_fallo.insert(t.fid);
      REXLOG_WARN("dbz3 AR charla: modelo {} no disponible: sale el retrato nativo", t.fid);
    } else {
      g_charla_disco.insert(t.fid);
      if (t.memoria) {
        REXLOG_INFO("dbz3 AR charla: modelo {} listo, {} triangulos, {} bocas, cintura {:.1f} coronilla {:.1f} rumbo {:.2f} reposo {}", t.fid,
                    f.sk.malla.tris.size(), f.sk.boca_h.empty() ? 0 : f.sk.boca_p.size() / f.sk.boca_h.size(), f.base, f.techo, f.rumbo, f.reposo);
        f.visto = ahora;
        g_charla[t.fid] = std::move(f);
      }
    }
    g_charla_tareas.erase(g_charla_tareas.begin() + std::ptrdiff_t(i));
  }
  while (!adelanto && !g_charla_cola.empty()) {
    const int fid = g_charla_cola.front();
    g_charla_cola.erase(g_charla_cola.begin());
    if (g_charla_disco.contains(fid) || g_charla_fallo.contains(fid) ||
        std::any_of(g_charla_tareas.begin(), g_charla_tareas.end(), [&](const auto& t) { return t.fid == fid; })) continue;
    g_charla_tareas.push_back({fid, false, std::async(std::launch::async, TrabajarCharla, fid, g_charla_mod.contains(fid), false)});
    adelanto = true;
  }
  std::erase_if(g_charla, [&](const auto& p) { return ahora - p.second.visto > 240; });
}

// El modelo en memoria, o nulo mientras llega.
FigCharla* FigDeCharla(int fid) {
  if (const auto it = g_charla.find(fid); it != g_charla.end()) {
    it->second.visto = ImGui::GetFrameCount();
    return &it->second;
  }
  // Si está preparándose en disco, se lee al terminar: dos hornos del mismo modelo escribirían los mismos ficheros.
  if (!g_charla_fallo.contains(fid) &&
      std::none_of(g_charla_tareas.begin(), g_charla_tareas.end(), [&](const auto& t) { return t.fid == fid; }))
    g_charla_tareas.push_back({fid, true, std::async(std::launch::async, TrabajarCharla, fid, g_charla_mod.contains(fid), true)});
  return nullptr;
}
bool TexturasCharla(FigCharla& f) {
  if (!dbz3::another_road::GraficosDisponiblesAR()) return false;
  if (const auto g = dbz3::another_road::GeneracionAR(); g != f.generacion) {
    f.sk.tx.clear(), f.generacion = g, f.tex_usada.clear(), f.tex_siguiente = 0;
  }
  if (f.tex_usada.empty() && !f.sk.imgs.empty()) {
    // CIERRE50-V1: solo las texturas que la malla (ya recortada) usa; el resto, huecos para no mover t.tex.
    f.tex_usada.assign(f.sk.imgs.size(), 0);
    for (const auto& t : f.sk.malla.tris)
      if (t.tex >= 0 && size_t(t.tex) < f.tex_usada.size()) f.tex_usada[size_t(t.tex)] = 1;
    f.sk.tx.resize(f.sk.imgs.size());
  }
  const auto t0 = std::chrono::steady_clock::now();
  for (int n = 0; f.tex_siguiente < f.sk.imgs.size();) {
    const size_t i = f.tex_siguiente;
    if (!f.tex_usada[i]) {
      ++f.tex_siguiente;
      continue;
    }
    if (n >= 2 && std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(3)) return false;
    auto tex = ps2::Crear(f.sk.imgs[i], false);
    if (!tex) return false;
    f.sk.tx[i] = std::move(tex);
    ++f.tex_siguiente, ++n;
  }
  return true;
}
}  // namespace
}  // namespace dbz3::pasarela::nave

namespace dbz3::another_road::charla3d {
namespace nave = dbz3::pasarela::nave;

int Modelo(const std::string& clave, const retratos::Variante& v) {
  // -1 sin determinar o -2 contradictoria: la forma base.
  const int forma = std::max(v.forma, 0);
  int fid = -1;
  if (clave == "bab") {
    fid = b3::ModeloDialogo(clave);
  } else {
    const auto f = b3::ResolverLuchador(clave.c_str(), forma);
    if (f.es_mod) {
      fid = b3::ModeloProveedor(f.vuelo, f.forma);
    } else if (f.id_b3 >= 0) {
      if (clave == "trf" && f.id_b3 == 8 && f.forma >= 0 && f.forma < 2 && f.traje >= 3)
        return nave::kCharlaTrunks + f.forma;
      int traje = 0;
      if (v.traje == "armadura") traje = trunks20::kTrajeNativo;
      else if (v.traje.size() > 1 && v.traje[0] == 't') traje = std::atoi(v.traje.c_str() + 1);
      return nave::FidB3(f.id_b3, traje, f.forma);
    }
  }
  if (fid >= 0) nave::g_charla_mod.insert(fid);
  return fid;
}

bool Adelantar(const std::string& clave, const retratos::Variante& v, bool memoria) {
  nave::LatidoCharla();
  const int fid = Modelo(clave, v);
  if (fid < 0) return true;
  if (memoria) {
    auto* f = nave::FigDeCharla(fid);
    return f ? nave::TexturasCharla(*f) : nave::g_charla_fallo.contains(fid);
  }
  if (!nave::g_charla_disco.contains(fid) && !nave::g_charla_fallo.contains(fid) &&
             std::find(nave::g_charla_cola.begin(), nave::g_charla_cola.end(), fid) == nave::g_charla_cola.end()) {
    nave::g_charla_cola.push_back(fid);
  }
  return true;
}

const Vista& EnPantalla(int plaza) { return nave::g_charla_plaza[std::clamp(plaza, 0, 2)].v; }

void Soltar() {
  if (nave::g_charla.empty() && nave::g_charla_cola.empty() && nave::g_charla_tareas.empty()) return;
  nave::LatidoCharla();  // lo que siga en marcha se recoge al terminar, sin esperar
  nave::g_charla.clear();
  nave::g_charla_cola.clear();
  for (auto& p : nave::g_charla_plaza) p = {};
}

bool Dibujar(ImDrawList* dl, const std::string& clave, const retratos::Variante& v, ImVec2 p0, ImVec2 p1, const Toma& t) {
  using namespace dbz3::pasarela::nave;
  if (!dl || p1.x <= p0.x || p1.y <= p0.y) return false;
  LatidoCharla();
  auto& s = g_charla_plaza[std::clamp(t.plaza, 0, 2)];
  const int cuadro = ImGui::GetFrameCount();
  const double ahora = ImGui::GetTime();
  const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.f, .1f);
  if (cuadro - s.cuadro > 2) s = {};  // otra pantalla
  s.cuadro = cuadro;

  const int pedido = Modelo(clave, v);
  if (s.pedido != pedido) s.pedido = pedido, s.espera = ahora;
  s.v.dibujado = s.v.cargando = false;
  s.v.cuadro = cuadro;
  FigCharla* f = pedido >= 0 ? FigDeCharla(pedido) : nullptr;
  if (f && !TexturasCharla(*f)) f = nullptr;
  constexpr float kMedio = .11f;  // relevo de forma: la figura se apaga, cambia y se enciende
  const bool otro = s.v.clave != clave;
  if (f && s.fid != pedido) {
    if (s.fid < 0 || otro || (s.cambio > 0 && s.cambio <= kMedio)) {
      s = {};
      s.cuadro = cuadro, s.cambio = kMedio, s.fid = s.pedido = pedido, s.desde = s.espera = ahora;
      s.v = {clave, v.traje, v.forma, pedido};
      s.v.cuadro = cuadro;
    } else if (s.cambio <= 0) s.cambio = 2 * kMedio;
  }
  if (s.fid != pedido || !f) {
    // Mientras llega la forma nueva sigue la de antes; otro personaje no puede hablar con ese cuerpo.
    f = s.fid >= 0 && !otro ? FigDeCharla(s.fid) : nullptr;
    s.v.cargando = pedido >= 0 && !g_charla_fallo.contains(pedido);
    if (!f || !TexturasCharla(*f)) return s.v.cargando && !t.esperado && ahora - s.espera < 1.0;
  }
  s.cambio = std::max(0.f, s.cambio - dt);

  // Gesto: entra al empezar la línea y vuelve solo al reposo.
  const auto g = GestoDe(t.expresion);
  if (t.linea != s.linea) {
    s.linea = t.linea;
    if (t.linea >= 0 && g.peso > 0) s.clip = g.clip, s.gesto_t = ahora;
  }
  const float tg = float(ahora - s.gesto_t);
  const auto& c = f->tk.clip[s.clip];
  const bool vivo = t.linea >= 0 && g.peso > 0 && g.clip == s.clip && c.cuadros && (g.mantener || tg < std::max(.55f, c.cuadros / 60.f));
  s.peso += std::clamp((vivo ? g.peso : 0.f) - s.peso, -dt / .28f, dt / .2f);

  static std::vector<ps2::M34> w;
  EjesCharla(*f, float(ahora - s.desde) + t.plaza * .9f, s.clip, tg, dialogo::Suave(s.peso), w);

  // Boca del propio personaje: visemas mientras sale el texto; cerrada al acabar.
  if (!f->sk.boca_h.empty()) {
    const uint32_t paso = uint32_t(ahora * 11.0);
    const int visema = t.saliendo ? int((paso * 2654435761u >> 27) % 6) : 0;
    const int de = g_boca_fig;
    g_boca_fig = 7300 + t.plaza;  // id propio, fuera de las plazas de B2
    g_boca_b2[g_boca_fig] = g.boca * 6 + visema;
    BocaLips(f->sk, w);
    g_boca_b2.erase(g_boca_fig);
    g_boca_fig = de;
  }

  // Se gira el cuerpo para que la cabeza quede donde toca. Nunca se refleja.
  const float meta = Mirada(t.derecha, t.acompanado), rumbo = RumboCharla(*f, w);
  const auto vuelta = [](float a) { return std::remainder(a, 6.2831853f); };
  const float giro = vuelta(meta - f->rumbo) + std::clamp(vuelta(f->rumbo - rumbo), -1.2f, 1.2f);
  const ps2::V3 cab = f->cabeza >= 0 ? ps2::V3{w[size_t(f->cabeza)].m[3], 0, w[size_t(f->cabeza)].m[11]} : f->centro;
  const float cx = cab.x * std::cos(giro) + cab.z * std::sin(giro);
  if (s.nuevo) s.giro = giro, s.cx = cx, s.nuevo = false;
  const float sigue = 1.f - std::exp(-dt * 7.f);
  s.giro += vuelta(giro - s.giro) * sigue;
  s.cx += (cx - s.cx) * sigue;
  s.v.mirada = vuelta(rumbo + s.giro);

  const float co = std::cos(s.giro), se = std::sin(s.giro);
  float izq = 0, der = 0;  // hasta dónde llega el pelo a cada lado de la cabeza
  for (size_t i = 0; i < f->sk.malla.tris.size(); ++i) {
    const auto& a = f->sk.malla.tris[i];
    auto& b = f->sk.posada.tris[i];
    for (int k = 0; k < 3; ++k) {
      b.p[k] = w[a.hueso[k]].por(a.p[k]), b.n[k] = w[a.hueso[k]].gira(a.n[k]);
      if (!f->testa[a.hueso[k]]) continue;
      const float x = b.p[k].x * co + b.p[k].z * se - s.cx;
      izq = std::min(izq, x), der = std::max(der, x);
    }
  }

  // Encuadre: la cintura en el borde de abajo y la coronilla arriba. Cámara larga a la altura de los ojos.
  const float base = t.cabeza ? f->ojos - .16f * f->sk.alto * (f->techo - f->ojos) / (f->techo - f->base) : f->base;
  const float k = (p1.y - p0.y) * (t.cabeza ? 1.f : Talla(f->sk.alto)) / (f->techo - base);
  ps2::Camara cam;
  cam.ok = true;
  cam.fov = .26f;
  cam.h = {(p1.x - p0.x) * .5f, (p1.y - p0.y) * .5f};
  cam.c = {(p0.x + p1.x) * .5f, p1.y - k * (f->ojos - base)};
  if (!t.cabeza) {  // una melena larga aparta la figura del borde de la ventana
    const float ancho = ImGui::GetIO().DisplaySize.x, aire = ancho * .012f;
    cam.c.x += std::clamp(aire - (cam.c.x + k * izq), 0.f, ancho * .1f) - std::clamp(cam.c.x + k * der - (ancho - aire), 0.f, ancho * .1f);
  }
  cam.m[0] = cam.m[5] = cam.m[10] = cam.m[15] = 1;
  cam.m[13] = -f->ojos;
  cam.m[14] = -cam.Foco() / k;
  ps2::Escena::Toon toon;
  toon.borde = f->sk.alto * BordeFig(2);
  toon.rampa = f->sk.rampa.empty() ? nullptr : &f->sk.rampa;
  toon.agrupar = true;
  static ps2::Escena escena;
  escena.Empezar();
  static const ps2::LuzCombate luz{{-.57735f, .57735f, .57735f}, 0.f};  // la del combate, como en el mapa
  ps2::PonerLuzCombate(&luz);
  escena.Poner(cam, f->sk.posada, f->sk.tx, {-s.cx, 0, 0}, s.giro, 1.f, toon);
  ps2::PonerLuzCombate(nullptr);
  heroe::tandas::Preparar(dl);
  // Sólo se corta por abajo: el pelo y los brazos pueden salir de la caja.
  dl->PushClipRect({-1e5f, -1e5f}, {1e5f, p1.y}, true);
  const int n0 = dl->VtxBuffer.Size;
  contorno::Pintar(escena, dl);
  dl->PopClipRect();
  const float m = s.cambio > 0 ? std::min(1.f, std::abs(s.cambio - kMedio) / kMedio) : 1.f;
  const auto tinte = ImGui::ColorConvertU32ToFloat4(t.tinte);
  if (m < 1 || (t.tinte & 0xffffff) != 0xffffff)
    for (int i = n0; i < dl->VtxBuffer.Size; ++i) {
      auto& q = dl->VtxBuffer[i].col;
      const auto por = [&](int d, float x) { return ImU32(float((q >> d) & 255) * x * m) << d; };
      q = (q & IM_COL32_A_MASK) | por(IM_COL32_R_SHIFT, tinte.x) | por(IM_COL32_G_SHIFT, tinte.y) | por(IM_COL32_B_SHIFT, tinte.z);
    }
  s.v.dibujado = s.fid == pedido;
  return true;
}
}  // namespace dbz3::another_road::charla3d

namespace dbz3::pasarela::nave {
