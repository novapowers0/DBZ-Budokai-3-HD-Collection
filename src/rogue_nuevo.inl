// dbz3 - Dragon Rogue rework (R1, 25/12/2026): datos, mapa de nodos, mazo, reliquias, eventos, tienda, descanso y jefes.
// Se incluye dentro de rogue.cpp (mismo candado g_mu). Interruptor: dbz3_rogue_nuevo o
// DBZ3_TEST_ROGUE_NUEVO=1 en pruebas. Datos: res/datos/rogue_nuevo_*.toml. El mapa se guarda en rogue_rework_fiable.toml.
namespace nuevo {


namespace S = ::dbz3::ingame::style;
namespace Rx = ::dbz3::survivors;

constexpr uint16_t NUp = 0x0001, NDown = 0x0002, NLeft = 0x0004, NRight = 0x0008, NA = 0x1000, NB = 0x2000, NX = 0x4000,
                   NY = 0x8000;
constexpr int kNTopeVida = kVidaMaxNueva, kNCaps = 7;

bool PruebaForzada() {
  const char* t = std::getenv("DBZ3_TEST_ROGUE_NUEVO");
  return t && t[0] && t[0] != '0';
}

bool ActivadoPorDefecto() {
#ifdef DBZ3_ROGUE_NUEVO_FORZAR
  return true;
#else
  return REXCVAR_GET(dbz3_rogue_nuevo) || PruebaForzada();
#endif
}

bool Activo() {
  switch (g_motor.load()) {
    case Motor::Clasico: return false;
    case Motor::Nuevo: return true;
    default: return ActivadoPorDefecto();
  }
}

// ---- idioma (7: es,en,fr,de,it,pt,ja) ----
int Lang() {
  const char* c = ::dbz3::i18n::LangCode();
  if (!c) return 1;
  if (c[0] == 'e' && c[1] == 's') return 0;
  if (c[0] == 'f') return 2;
  if (c[0] == 'd') return 3;
  if (c[0] == 'i') return 4;
  if (c[0] == 'p') return 5;
  if (c[0] == 'j') return 6;
  return 1;
}
const char* L7(const char* es, const char* en, const char* fr, const char* de, const char* it, const char* pt = nullptr,
               const char* ja = nullptr) {
  switch (Lang()) {
    case 0: return es;
    case 2: return fr ? fr : en;
    case 3: return de ? de : en;
    case 4: return it ? it : en;
    case 5: return pt ? pt : en;
    case 6: return ja ? ja : en;
    default: return en;
  }
}
const std::string& S7(const std::string* a) {
  const int l = Lang();
  if (!a[l].empty()) return a[l];
  if (!a[1].empty()) return a[1];
  return a[0];
}

uint32_t HashN(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b * 0x85EBCA6Bu + 0x7F4A7C15u);
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  h *= 0x297A2D39u;
  h ^= h >> 15;
  return h;
}
std::string Num(int n) { return std::to_string(n); }
struct EstadoN;
uint32_t SemM(const EstadoN& e);

// ---- datos ----
struct CartaDef {
  std::string id, efe, efe2;
  int cat = 0, rareza = 1, val = 0, val2 = 0, precio = 60, max = 2;
  bool maldita = false, cambia_juego = false;
  std::string nom[7], txt[7];
};
struct ReliquiaDef {
  std::string id, efe, efe2;
  std::string abre_jefe;   // no sale en las ofertas hasta vencer a ese jefe una vez
  int val = 0, val2 = 0, rareza = 1;
  bool inicial = false, cambia_juego = false;
  std::string nom[7], txt[7];
};
struct OpcionEv {
  std::string texto[7], efe;
  int val = 0;
};
struct EventoDef {
  std::string id;
  int pj = 0;
  std::string tit[7], tex[7];
  std::vector<OpcionEv> ops;
};
struct JefeDef {   // jefes y elites; [1] = desde media vida
  std::string id, nom[7], regla[7], como[7];
  int pj = -1, vida = 0, armadura[2] = {}, abre_s[2] = {5, 5};
  std::string abre[2];                  // jugada (suceso del motor) que abre su armadura
  std::vector<std::string> trucos[2];   // "suceso>accion:valor"
  bool elite = false;
};
struct PactoDef {
  std::string id, efe, efe2, nom[7], txt[7];
  int val = 0, val2 = 0, rareza = 1;
};

std::vector<CartaDef> g_cartas;
std::vector<ReliquiaDef> g_reliquias;
std::vector<EventoDef> g_eventos;
std::vector<JefeDef> g_jefes;
std::vector<PactoDef> g_pactos;
bool g_datos_leidos = false;

// Todo efecto que pueda aparecer en las cartas, reliquias o pactos tiene codigo aqui (y en AplicarEfe/Escalar).
// comprobar_datos.py comprueba que ningun TOML usa un efecto fuera de esta lista.
const char* const kEfectosValidos[] = {
    "dano_hecho", "dano_recibido", "ki", "vida_max", "cura", "recupera", "cambio", "capsula", "forma", "mitad", "fusion",
    "zeni", "dano_jefe", "dano_elite", "recibido_jefe", "recibido_elite", "hueco", "armadura_rota", "cura_jefe", "sello",
    "rival_hp", "precio", "descanso", "cond_vida_baja", "cond_vida_alta", "cond_por_caps", "cond_por_reliquia",
    "cond_mazo_corto", "cond_zeni", "cond_maldicion", "cond_primer_combate", "cond_tras_descanso", "cond_elite_o_jefe",
    "cond_por_ki", "cond_por_cuerpo", "cond_por_apoyo", "cond_por_evo", "cond_sin_caps"};
const char* const kEfectosEvento[] = {"curar", "vida_max", "vida_menos", "zeni", "cambio", "carta", "reliquia",
                                      "pacto", "maldicion", "mejorar", "quitar", "nada"};
bool EfectoValido(const std::string& e) {
  if (e.empty()) return true;
  if (e.find('>') != std::string::npos) return motor::Leer(e, 0, nullptr);   // jugada: la aplica el motor del combate
  for (const char* x : kEfectosValidos)
    if (e == x) return true;
  return false;
}
bool EfectoEventoValido(const std::string& e) {
  for (const char* x : kEfectosEvento)
    if (e == x) return true;
  return false;
}

const CartaDef* CartaDe(const std::string& id) {
  for (const CartaDef& c : g_cartas) if (c.id == id) return &c;
  return nullptr;
}
const ReliquiaDef* ReliquiaDe(const std::string& id) {
  for (const ReliquiaDef& r : g_reliquias) if (r.id == id) return &r;
  return nullptr;
}
const PactoDef* PactoDe(const std::string& id) {
  for (const PactoDef& p : g_pactos) if (p.id == id) return &p;
  return nullptr;
}
int JefeIdxPorPj(int pj) {
  for (size_t k = 0; k < g_jefes.size(); ++k) if (!g_jefes[k].elite && g_jefes[k].pj == pj) return int(k);
  return -1;
}
int JefeIdxPorId(const char* id) {
  for (size_t k = 0; k < g_jefes.size(); ++k) if (g_jefes[k].id == id) return int(k);
  return -1;
}

std::string LeerArchivo(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
void LeerLangs(const toml::table& x, const char* k, std::string out[7]) {
  for (int i = 0; i < 7; ++i) out[i].clear();
  if (const toml::array* a = x[k].as_array()) {
    int i = 0;
    for (const toml::node& n : *a) {
      if (i < 7) out[i] = n.value_or(std::string());
      ++i;
    }
  }
  for (int i = 1; i < 7; ++i)
    if (out[i].empty()) out[i] = !out[1].empty() ? out[1] : out[0];
}

std::filesystem::path CarpetaDatos() { return Rx::RutaMejoras().parent_path() / "datos"; }

void CargarDatos() {
  if (g_datos_leidos) return;
  g_datos_leidos = true;
  const std::filesystem::path dir = CarpetaDatos();
  auto leer = [&dir](const char* n, toml::table* out) {
    try {
      const std::string s = LeerArchivo(dir / n);
      if (!s.empty()) *out = toml::parse(s);
    } catch (const toml::parse_error& e) {
      REXLOG_WARN("dbz3 rogue: rework: {} ilegible ({})", n, e.description());
    }
  };
  toml::table tc, tr, te, tj, tp;
  leer("rogue_nuevo_cartas.toml", &tc);
  leer("rogue_nuevo_reliquias.toml", &tr);
  leer("rogue_nuevo_eventos.toml", &te);
  leer("rogue_nuevo_jefes.toml", &tj);
  leer("rogue_nuevo_pactos.toml", &tp);
  int cjCartas = 0, cjRel = 0, rechazos = 0;
  if (const toml::array* a = tc["carta"].as_array()) {
    for (const toml::node& n : *a) {
      const toml::table* x = n.as_table();
      if (!x) continue;
      CartaDef c;
      c.id = (*x)["id"].value_or(std::string());
      if (c.id.empty()) continue;
      c.cat = std::clamp(int((*x)["cat"].value_or(int64_t(0))), 0, 3);
      c.rareza = std::clamp(int((*x)["rareza"].value_or(int64_t(1))), 1, 3);
      c.efe = (*x)["efe"].value_or(std::string());
      c.val = int((*x)["val"].value_or(int64_t(0)));
      c.efe2 = (*x)["efe2"].value_or(std::string());
      c.val2 = int((*x)["val2"].value_or(int64_t(0)));
      c.precio = std::max(1, int((*x)["precio"].value_or(int64_t(60))));
      c.max = std::clamp(int((*x)["max"].value_or(int64_t(2))), 1, 99);
      c.maldita = int((*x)["maldita"].value_or(int64_t(0))) != 0;
      c.cambia_juego = (*x)["cambia_juego"].value_or(false);
      LeerLangs(*x, "nom", c.nom);
      LeerLangs(*x, "txt", c.txt);
      if (!EfectoValido(c.efe) || !EfectoValido(c.efe2)) {
        REXLOG_ERROR("dbz3 rogue: rework: carta {} con efecto sin codigo ('{}' / '{}'): no se carga", c.id, c.efe, c.efe2);
        ++rechazos;
        continue;
      }
      if (c.cambia_juego) ++cjCartas;
      g_cartas.push_back(std::move(c));
    }
  }
  if (const toml::array* a = tr["reliquia"].as_array()) {
    for (const toml::node& n : *a) {
      const toml::table* x = n.as_table();
      if (!x) continue;
      ReliquiaDef r;
      r.id = (*x)["id"].value_or(std::string());
      if (r.id.empty()) continue;
      r.efe = (*x)["efe"].value_or(std::string());
      r.val = int((*x)["val"].value_or(int64_t(0)));
      r.efe2 = (*x)["efe2"].value_or(std::string());
      r.val2 = int((*x)["val2"].value_or(int64_t(0)));
      r.rareza = std::clamp(int((*x)["rareza"].value_or(int64_t(1))), 1, 3);
      r.inicial = int((*x)["inicial"].value_or(int64_t(0))) != 0;
      r.cambia_juego = (*x)["cambia_juego"].value_or(false);
      r.abre_jefe = (*x)["abre_jefe"].value_or(std::string());
      LeerLangs(*x, "nom", r.nom);
      LeerLangs(*x, "txt", r.txt);
      if (!EfectoValido(r.efe) || !EfectoValido(r.efe2)) {
        REXLOG_ERROR("dbz3 rogue: rework: reliquia {} con efecto sin codigo ('{}' / '{}'): no se carga", r.id, r.efe, r.efe2);
        ++rechazos;
        continue;
      }
      if (r.cambia_juego) ++cjRel;
      g_reliquias.push_back(std::move(r));
    }
  }
  if (const toml::array* a = te["evento"].as_array()) {
    for (const toml::node& n : *a) {
      const toml::table* x = n.as_table();
      if (!x) continue;
      EventoDef e;
      e.id = (*x)["id"].value_or(std::string());
      if (e.id.empty()) continue;
      e.pj = int((*x)["pj"].value_or(int64_t(0)));
      LeerLangs(*x, "tit", e.tit);
      LeerLangs(*x, "tex", e.tex);
      if (const toml::array* oa = (*x)["op"].as_array()) {
        for (const toml::node& on : *oa) {
          const toml::table* ot = on.as_table();
          if (!ot) continue;
          OpcionEv o;
          LeerLangs(*ot, "txt", o.texto);
          o.efe = (*ot)["efe"].value_or(std::string());
          o.val = int((*ot)["val"].value_or(int64_t(0)));
          if (!EfectoEventoValido(o.efe)) {
            REXLOG_ERROR("dbz3 rogue: rework: evento {} con efecto sin codigo ('{}')", e.id, o.efe);
            ++rechazos;
            continue;
          }
          e.ops.push_back(std::move(o));
        }
      }
      g_eventos.push_back(std::move(e));
    }
  }
  for (const char* clase : {"jefe", "elite"}) {
    const toml::array* a = tj[clase].as_array();
    if (!a) continue;
    for (const toml::node& n : *a) {
      const toml::table* x = n.as_table();
      if (!x) continue;
      JefeDef j;
      j.id = (*x)["id"].value_or(std::string());
      if (j.id.empty()) continue;
      j.elite = clase[0] == 'e';
      j.pj = int((*x)["pj"].value_or(int64_t(-1)));
      j.vida = int((*x)["vida"].value_or(int64_t(0)));
      for (int k = 0; k < 2; ++k) {
        const std::string pre = k && !j.elite ? "f2_" : "";   // la elite no cambia a media vida
        j.armadura[k] = std::clamp(int((*x)[pre + "armadura"].value_or(int64_t(0))), 0, 90);
        j.abre[k] = (*x)[pre + "abre"].value_or(std::string());
        j.abre_s[k] = std::clamp(int((*x)[pre + "abre_s"].value_or(int64_t(5))), 1, 20);
        if (const toml::array* ta = (*x)[pre + "trucos"].as_array())
          for (const toml::node& t : *ta) j.trucos[k].push_back(t.value_or(std::string()));
        for (const std::string& t : j.trucos[k]) {
          if (motor::Leer(t.substr(0, t.find(':')), 0, nullptr)) continue;
          REXLOG_ERROR("dbz3 rogue: rework: jefe {} con truco sin codigo ('{}')", j.id, t);
          ++rechazos;
        }
        if (j.armadura[k] > 0 && motor::SucesoDe(j.abre[k]) < 0) {   // una armadura que nada abre no se puede vencer
          REXLOG_ERROR("dbz3 rogue: rework: jefe {}: nada abre su armadura ('{}'): se quita", j.id, j.abre[k]);
          j.armadura[k] = 0;
          ++rechazos;
        }
      }
      LeerLangs(*x, "nom", j.nom);
      LeerLangs(*x, "regla", j.regla);
      LeerLangs(*x, "como", j.como);
      g_jefes.push_back(std::move(j));
    }
  }
  if (const toml::array* a = tp["pacto"].as_array()) {
    for (const toml::node& n : *a) {
      const toml::table* x = n.as_table();
      if (!x) continue;
      PactoDef p;
      p.id = (*x)["id"].value_or(std::string());
      if (p.id.empty()) continue;
      p.efe = (*x)["efe"].value_or(std::string());
      p.val = int((*x)["val"].value_or(int64_t(0)));
      p.efe2 = (*x)["efe2"].value_or(std::string());
      p.val2 = int((*x)["val2"].value_or(int64_t(0)));
      p.rareza = std::clamp(int((*x)["rareza"].value_or(int64_t(1))), 1, 3);
      LeerLangs(*x, "nom", p.nom);
      LeerLangs(*x, "txt", p.txt);
      if (!EfectoValido(p.efe) || !EfectoValido(p.efe2)) {
        REXLOG_ERROR("dbz3 rogue: rework: pacto {} con efecto sin codigo ('{}' / '{}'): no se carga", p.id, p.efe, p.efe2);
        ++rechazos;
        continue;
      }
      g_pactos.push_back(std::move(p));
    }
  }
  REXLOG_INFO("dbz3 rogue: rework: {} cartas ({} cambia_juego), {} reliquias ({} cambia_juego), {} eventos, {} jefes y elites, {} pactos; efectos sin codigo {}",
              g_cartas.size(), cjCartas, g_reliquias.size(), cjRel, g_eventos.size(), g_jefes.size(), g_pactos.size(), rechazos);
}

// ---- estado de la partida (rogue_rework.toml) ----
struct CartaMazo {
  std::string id;
  int niv = 0;   // 0 base, 1 mejorada, 2 combinada
};
struct EstadoN {
  bool activo = false;
  uint32_t semilla = 0, mapa_semilla = 0;
  int64_t id_partida = 0;
  bool anadidos = false;   // MODOS-08 al empezar: el sorteo de rivales no cambia a mitad de partida
  std::string camino;
  int jugador = 0, dif = 0, traje = -1;   // R1 no duplicaba el traje del indice
  int vida = 3000, vida_max = 3000, zeni = 0;
  int acto = 0, piso = 0;
  std::vector<int> ruta;   // slot elegido en cada columna del acto (-1 sin elegir)
  std::vector<CartaMazo> mazo;
  std::vector<std::string> reliquias, pactos, vistos;
  std::vector<int> pelea_col, pelea_slot;   // por numero de pelea ganada/elegida: columna global y slot
  int cambios_extra = 0;
  int combates_ganados = 0;
  int jefes = 0;
  int ultimo_tipo = -1;
  // fase de pantalla
  int fase = 0;   // 0 mapa, 1 premio carta, 2 premio reliquia, 3 evento, 4 tienda, 5 descanso, 6 elegir carta, 7 brief
  int mapa_cursor = 0;
  int premio = 0;   // 1 combate, 2 elite, 3 jefe
  int premio_cursor = 1, premio_rerolls = 0, premio_usados = 0;
  bool premio_carta_hecha = false;
  std::vector<std::string> oferta_cartas, oferta_reliquias;
  int evento = -1, evento_cursor = 0, evento_res = -1;
  // tienda
  std::vector<std::string> tienda_cartas;
  std::string tienda_rel;
  std::vector<int> tienda_precios, tienda_vendida;
  int tienda_rel_precio = 0;
  bool tienda_rel_vendida = false;
  int tienda_borrar_precio = 0;
  bool tienda_quitar_usado = false;
  int tienda_cursor = 0;
  // descanso
  int desc_cursor = 0, pacto_ofrecido = -1;
  // seleccion de carta
  int sel_modo = 0, sel_cursor = 0, sel_a = -1, sel_volver = 0;
  int sel_pagina = 0;
};

EstadoN g_e;
std::vector<std::string> g_vencidos;   // jefes vencidos alguna vez: sus reliquias entran en las ofertas (no es de la partida)
struct ArchivoEstado {
  Lectura lectura = Lectura::Ausente;
  EstadoN estado;
  std::vector<std::string> vencidos;
  std::string texto;
};

ArchivoEstado g_principal, g_respaldo;
bool g_rotar_principal = false;
std::string g_estado_escrito;
uint32_t SemM(const EstadoN& e) { return e.mapa_semilla ? e.mapa_semilla : e.semilla; }

std::filesystem::path RutaPiloto() { return ::dbz3::settings::UserDataRoot() / "rogue_rework.toml"; }
std::filesystem::path RutaRework() { return ::dbz3::settings::UserDataRoot() / "rogue_rework_fiable.toml"; }
std::filesystem::path RutaRespaldo() {
  auto p = RutaRework();
  p += ".bak";
  return p;
}

bool MismaPartida(const EstadoN& e, const Partida& p, const std::string& camino, int dif, int64_t id) {
  return e.semilla == p.semilla && e.camino == camino && e.jugador == p.jugador && e.dif == dif &&
         (e.traje < 0 || e.traje == p.traje) && e.id_partida == id;
}

bool MismaPartida(const EstadoN& a, const EstadoN& b) {
  return MismaPartida(a, Partida{b.jugador, b.traje, b.semilla}, b.camino, b.dif, b.id_partida);
}

std::string Serializar() {
  std::ostringstream o;
  o << "# Dragon Rogue rework (src/rogue_nuevo_inl): estado de la partida nueva. No editar con el juego abierto.\n";
  o << "version = 3\nactivo = " << (g_e.activo ? "true" : "false") << "\nsemilla = " << g_e.semilla
    << "\nmapa_semilla = " << g_e.mapa_semilla << "\ncamino = " << toml::value<std::string>(g_e.camino)
    << "\njugador = " << g_e.jugador << "\ndif = " << g_e.dif << "\nvida = " << g_e.vida
    << "\nvida_max = " << g_e.vida_max << "\nzeni = " << g_e.zeni << "\nacto = " << g_e.acto << "\npiso = " << g_e.piso
    << "\nfase = " << g_e.fase << "\ncombates_ganados = " << g_e.combates_ganados << "\njefes = " << g_e.jefes
    << "\nultimo_tipo = " << g_e.ultimo_tipo << "\ncambios_extra = " << g_e.cambios_extra << "\nmapa_cursor = "
    << g_e.mapa_cursor << "\npremio = " << g_e.premio << "\npremio_cursor = " << g_e.premio_cursor << "\npremio_rerolls = "
    << g_e.premio_rerolls << "\npremio_usados = " << g_e.premio_usados << "\npremio_carta_hecha = "
    << (g_e.premio_carta_hecha ? "true" : "false") << "\nevento = " << g_e.evento << "\nevento_cursor = "
    << g_e.evento_cursor << "\nevento_res = " << g_e.evento_res << "\ntienda_rel_precio = " << g_e.tienda_rel_precio
    << "\ntienda_rel_vendida = " << (g_e.tienda_rel_vendida ? "true" : "false") << "\ntienda_borrar_precio = "
    << g_e.tienda_borrar_precio << "\ntienda_quitar_usado = " << (g_e.tienda_quitar_usado ? "true" : "false")
    << "\ntienda_cursor = " << g_e.tienda_cursor << "\ndesc_cursor = " << g_e.desc_cursor << "\npacto_ofrecido = "
    << g_e.pacto_ofrecido << "\nsel_modo = " << g_e.sel_modo << "\nsel_cursor = " << g_e.sel_cursor << "\nsel_a = "
    << g_e.sel_a << "\nsel_volver = " << g_e.sel_volver << "\nsel_pagina = " << g_e.sel_pagina << "\n";
  if (g_e.traje >= 0) o << "traje = " << g_e.traje << "\n";
  if (g_e.id_partida) o << "id_partida = " << g_e.id_partida << "\n";
  if (g_e.anadidos) o << "anadidos = true\n";
  auto sl = [&o](const char* k, const std::vector<std::string>& v) {
    o << k << " = [";
    for (size_t i = 0; i < v.size(); ++i) o << (i ? ", " : "") << toml::value<std::string>(v[i]);
    o << "]\n";
  };
  auto il = [&o](const char* k, const std::vector<int>& v) {
    o << k << " = [";
    for (size_t i = 0; i < v.size(); ++i) o << (i ? ", " : "") << v[i];
    o << "]\n";
  };
  il("ruta", g_e.ruta);
  il("pelea_col", g_e.pelea_col);
  il("pelea_slot", g_e.pelea_slot);
  sl("reliquias", g_e.reliquias);
  sl("pactos", g_e.pactos);
  sl("vistos", g_e.vistos);
  sl("jefes_vencidos", g_vencidos);
  sl("oferta_cartas", g_e.oferta_cartas);
  sl("oferta_reliquias", g_e.oferta_reliquias);
  sl("tienda_cartas", g_e.tienda_cartas);
  o << "tienda_rel = " << toml::value<std::string>(g_e.tienda_rel) << "\n";
  il("tienda_precios", g_e.tienda_precios);
  il("tienda_vendida", g_e.tienda_vendida);
  o << "cartas_mazo = " << g_e.mazo.size() << "\n";
  for (const CartaMazo& cm : g_e.mazo)
    o << "\n[[mazo]]\nid = " << toml::value<std::string>(cm.id) << "\nniv = " << cm.niv << "\n";
  return o.str();
}

// Una copia recuperada no rota sobre su propia fuente. Se conservan aparte las
// versiones corruptas y las partidas ajenas antes de sustituir un archivo.
bool ConservarArchivo(const std::filesystem::path& origen, std::error_code& ec) {
  for (int i = 0; ; ++i) {
    auto copia = origen;
    copia += i == 0 ? ".rescate" : ".rescate." + std::to_string(i);
    if (std::filesystem::copy_file(origen, copia, ec)) {
      REXLOG_WARN("dbz3 rogue: rework: {} conservado en {}", origen.filename().string(), copia.filename().string());
      return true;
    }
    if (ec != std::errc::file_exists) return false;
  }
}

bool EscribirEstado() {
  if (g_principal.lectura == Lectura::Protegida) return false;
  const std::string texto = Serializar();
  const bool con_recibo = g_hay && g_mapa_fiable && g_e.activo && g_e.id_partida == g_id_partida;
  if (con_recibo && texto != g_operacion.mapa && !RegistrarOperacion(0, &texto)) return false;
  if (texto == g_estado_escrito) return true;
  const auto p = RutaRework(), bak = RutaRespaldo();
  auto tmp = p;
  tmp += ".tmp.compat";   // R1 pudo dejar una copia .tmp pendiente; se conserva
  std::error_code ec;
  std::filesystem::create_directories(p.parent_path(), ec);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << texto;
    f.close();
    if (!f) {
      REXLOG_WARN("dbz3 rogue: rework: no se puede escribir {}", tmp.filename().string());
      return con_recibo;
    }
  }
  const auto cierre_confirmado = [](const ArchivoEstado& archivo) {
    return archivo.lectura == Lectura::Valida && archivo.estado.id_partida > 0 &&
           std::find(g_operacion.cerradas.begin(), g_operacion.cerradas.end(), archivo.estado.id_partida) != g_operacion.cerradas.end();
  };
  const bool rotar = g_rotar_principal && MismaPartida(g_principal.estado, g_e);
  if (!rotar && (g_principal.lectura == Lectura::Corrupta ||
                 (g_principal.lectura == Lectura::Valida && g_principal.estado.activo && !cierre_confirmado(g_principal)))) {
    ConservarArchivo(p, ec);
  }
  if (rotar && g_respaldo.lectura != Lectura::Protegida) {
    if (g_respaldo.lectura == Lectura::Corrupta ||
        (g_respaldo.lectura == Lectura::Valida && g_respaldo.estado.activo &&
         !MismaPartida(g_respaldo.estado, g_e) && !cierre_confirmado(g_respaldo))) {
      ConservarArchivo(bak, ec);
    }
    if (!ec) RotarRespaldo(p, bak, ec);
    if (!ec) g_respaldo = g_principal;
  }
  if (!ec) std::filesystem::rename(tmp, p, ec);
  if (ec) {
    REXLOG_WARN("dbz3 rogue: rework: no se puede guardar ({})", ec.message());
    return con_recibo;
  }
  g_principal = {Lectura::Valida, g_e, g_vencidos, texto};
  g_rotar_principal = true;
  g_estado_escrito = texto;
  return true;
}

bool ValidarMapa(const EstadoN& e);

ArchivoEstado CargarEstadoTexto(const std::string& texto, const std::string& nombre, bool piloto) {
  ArchivoEstado archivo;
  try {
    const auto t = toml::parse(texto);
    const auto version = t["version"].value_exact<int64_t>();
    const int esperada = piloto ? 2 : 3;
    if (version && *version > esperada) {
      archivo.lectura = Lectura::Protegida;
      REXLOG_WARN("dbz3 rogue: rework: {} es de una version mas nueva", nombre);
      return archivo;
    }
    if (version != esperada) throw std::runtime_error("version");
    const auto entero = [&t](const char* k, int minimo = std::numeric_limits<int>::min(),
                             int maximo = std::numeric_limits<int>::max()) {
      const auto v = t[k].value_exact<int64_t>();
      if (!v || *v < minimo || *v > maximo) throw std::runtime_error(k);
      return int(*v);
    };
    const auto sem = [&t](const char* k) {
      const auto v = t[k].value_exact<int64_t>();
      if (!v || *v < 0 || *v > std::numeric_limits<uint32_t>::max()) throw std::runtime_error(k);
      return uint32_t(*v);
    };
    const auto booleano = [&t](const char* k) {
      const auto v = t[k].value_exact<bool>();
      if (!v) throw std::runtime_error(k);
      return *v;
    };
    const auto cadena = [](const toml::node& n, const char* k) {
      auto id = n.value_exact<std::string>();
      if (!id) throw std::runtime_error(k);
      return std::move(*id);
    };
    const auto lista = [&t](const char* k) -> const toml::array& {
      const auto* a = t[k].as_array();
      if (!a) throw std::runtime_error(k);
      return *a;
    };
    const auto textos = [&lista, &cadena](const char* k) {
      std::vector<std::string> v;
      for (const auto& n : lista(k)) {
        auto id = cadena(n, k);
        if (id.empty()) throw std::runtime_error(k);
        v.push_back(std::move(id));
      }
      return v;
    };
    const auto enteros = [&lista](const char* k, int minimo, int maximo) {
      std::vector<int> v;
      for (const auto& n : lista(k)) {
        const auto i = n.value_exact<int64_t>();
        if (!i || *i < minimo || *i > maximo) throw std::runtime_error(k);
        v.push_back(int(*i));
      }
      return v;
    };
    EstadoN& e = archivo.estado;
    e.activo = booleano("activo");
    e.semilla = sem("semilla");
    e.mapa_semilla = sem("mapa_semilla");
    if (t.contains("id_partida")) {
      const auto id = t["id_partida"].value_exact<int64_t>();
      if (!id || *id < 1) throw std::runtime_error("id_partida");
      e.id_partida = *id;
    }
    e.anadidos = t["anadidos"].value_or(false);
    e.camino = t["camino"].value_exact<std::string>().value_or("");
    if (e.camino.empty() || CaminoDe(e.camino).id != e.camino) throw std::runtime_error("camino");
    e.jugador = entero("jugador", 0);
    e.dif = entero("dif", 0, 2);
    if (t.contains("traje")) e.traje = entero("traje", 0);
    if ((!piloto || e.id_partida) && (!e.id_partida || e.traje < 0)) throw std::runtime_error("identidad incompleta");
    e.vida_max = entero("vida_max", kVidaMinNueva, kNTopeVida);
    e.vida = entero("vida", 1, e.vida_max);
    e.zeni = entero("zeni", 0);
    e.acto = entero("acto", 0, kPisos);
    e.piso = entero("piso", 0, 7);
    e.fase = entero("fase", 0, 7);
    e.combates_ganados = entero("combates_ganados", 0, kPisos);
    e.jefes = entero("jefes", 0, e.combates_ganados);
    e.ultimo_tipo = entero("ultimo_tipo", -1, 5);
    e.cambios_extra = entero("cambios_extra");
    e.mapa_cursor = entero("mapa_cursor", 0, 3);
    e.premio = entero("premio", 0, 3);
    e.premio_cursor = entero("premio_cursor", 0);
    e.premio_rerolls = entero("premio_rerolls");
    e.premio_usados = entero("premio_usados", 0);
    e.premio_carta_hecha = booleano("premio_carta_hecha");
    e.evento = entero("evento", -1);
    e.evento_cursor = entero("evento_cursor", 0);
    e.evento_res = entero("evento_res", -1);
    e.tienda_rel_precio = entero("tienda_rel_precio", 0);
    e.tienda_rel_vendida = booleano("tienda_rel_vendida");
    e.tienda_borrar_precio = entero("tienda_borrar_precio", 0);
    e.tienda_quitar_usado = booleano("tienda_quitar_usado");
    e.tienda_cursor = entero("tienda_cursor", 0);
    e.desc_cursor = entero("desc_cursor", 0);
    e.pacto_ofrecido = entero("pacto_ofrecido", -1);
    e.sel_modo = entero("sel_modo", 0, 4);
    e.sel_cursor = entero("sel_cursor", 0);
    e.sel_a = entero("sel_a", -1);
    e.sel_volver = entero("sel_volver", 0, 7);
    e.sel_pagina = entero("sel_pagina", 0);
    e.ruta = enteros("ruta", -1, 3);
    e.pelea_col = enteros("pelea_col", 0, 2 * kPisos - 1);
    e.pelea_slot = enteros("pelea_slot", 0, 3);
    e.reliquias = textos("reliquias");
    e.pactos = textos("pactos");
    e.vistos = textos("vistos");
    archivo.vencidos = textos("jefes_vencidos");
    e.oferta_cartas = textos("oferta_cartas");
    e.oferta_reliquias = textos("oferta_reliquias");
    e.tienda_cartas = textos("tienda_cartas");
    if (const auto* n = t.get("tienda_rel")) e.tienda_rel = cadena(*n, "tienda_rel");
    else throw std::runtime_error("tienda_rel");
    e.tienda_precios = enteros("tienda_precios", 0, std::numeric_limits<int>::max());
    e.tienda_vendida = enteros("tienda_vendida", 0, 1);
    if (e.tienda_precios.size() != e.tienda_cartas.size() || e.tienda_vendida.size() != e.tienda_cartas.size())
      throw std::runtime_error("tienda");
    if (t.contains("mazo")) {
      for (const auto& n : lista("mazo")) {
        const auto* carta = n.as_table();
        if (!carta || !carta->get("id")) throw std::runtime_error("mazo");
        auto id = cadena(*carta->get("id"), "mazo");
        const auto niv = (*carta)["niv"].value_exact<int64_t>();
        if (id.empty() || !niv || *niv < 0 || *niv > 2) throw std::runtime_error("mazo");
        e.mazo.push_back({std::move(id), int(*niv)});
      }
    }
    if ((e.id_partida || t.contains("cartas_mazo")) &&
        size_t(entero("cartas_mazo", 0)) != e.mazo.size()) throw std::runtime_error("mazo incompleto");
    if (e.activo) {
      if (!ValidarMapa(e)) throw std::runtime_error("mapa o historial de combates");
      if (e.fase == 6) {
        if (e.sel_modo < 1 || (e.sel_volver != 0 && e.sel_volver != 4 && e.sel_volver != 5) ||
            (e.sel_modo == 4 && (e.sel_a < 0 || size_t(e.sel_a) >= e.mazo.size())))
          throw std::runtime_error("seleccion de cartas");
      }
      if (e.fase == 3) {
        if (!g_datos_leidos) CargarDatos();
        if (e.evento < 0 || size_t(e.evento) >= g_eventos.size() ||
            e.evento_res >= int(g_eventos[size_t(e.evento)].ops.size()))
          throw std::runtime_error("evento");
      }
    }
    archivo.lectura = Lectura::Valida;
    archivo.texto = texto;
    return archivo;
  } catch (const toml::parse_error& e) {
    REXLOG_WARN("dbz3 rogue: rework: {} ilegible ({})", nombre, e.description());
  } catch (const std::runtime_error& e) {
    REXLOG_WARN("dbz3 rogue: rework: {}: dato invalido ({})", nombre, e.what());
  }
  archivo.lectura = Lectura::Corrupta;
  return archivo;
}

ArchivoEstado CargarEstadoArchivo(const std::filesystem::path& p, bool piloto = false) {
  ArchivoEstado archivo;
  std::string texto;
  archivo.lectura = LeerCompleto(p, &texto);
  return archivo.lectura == Lectura::Valida ? CargarEstadoTexto(texto, p.filename().string(), piloto) : archivo;
}

// ---- plan del acto: 7 columnas (arranque, cuatro mezcladas, descanso o tienda, jefe) o 2 (preparacion y pelea) ----
bool PruebaJefes() {   // PRUEBA: un jefe por piso, en el orden del toml
  static const bool k = std::getenv("DBZ3_TEST_ROGUE_JEFES") != nullptr;
  return k;
}
int LargoActo(const Camino& c) { return c.rivales == "jefes" || c.rivales == "elo" ? 2 : 7; }
int TotalColumnas(const Camino& c) {
  int n = 21;                                            // torre, simulacion: tres actos
  if (c.id == "semana") n = 14;
  else if (c.rivales == "jefes" || c.rivales == "elo") n = 2 * std::max(1, c.combates);
  else if (c.combates <= 0 && c.id != "simulacion") n = 49;   // sin fin: siete actos
  if (PisosDePrueba() > 0) n = std::clamp(PisosDePrueba(), 1, n);
  return n;
}
// Cada piso los rivales pegan mas (% sobre lo normal; el aviso previo ya lo ensena como "Recibes"). Medido con pruebas/sim.
int RivalPega(const Camino& c, int colG) { return std::min(100, colG * (c.rivales == "elo" ? 10 : 5)); }
int NumActos(const Camino& c) { return (TotalColumnas(c) + LargoActo(c) - 1) / LargoActo(c); }

struct Plan {
  struct Col {
    int n = 1;
    std::vector<int> tipos;                     // 0 combate, 1 elite, 2 jefe, 3 evento, 4 tienda, 5 descanso
    std::vector<std::vector<int>> next;         // next[slot] = slots alcanzables en la columna siguiente
  };
  int acto = 0, nCols = 0;
  bool ultimoActo = false;
  std::vector<Col> cols;
};

Plan HacerPlanActo(const Camino& c, uint32_t semilla, int acto) {
  Plan p;
  p.acto = acto;
  const int largo = LargoActo(c), total = TotalColumnas(c), ini = acto * largo;
  p.nCols = std::clamp(total - ini, 0, largo);
  p.ultimoActo = ini + p.nCols >= total;
  p.cols.resize(size_t(p.nCols));
  auto baraja = [&](std::vector<int>* v, uint32_t sal) {
    for (int i = int(v->size()) - 1; i > 0; --i)
      std::swap((*v)[size_t(i)], (*v)[HashN(semilla, sal * 29u + uint32_t(i)) % uint32_t(i + 1)]);
  };
  for (int l = 0; l < p.nCols; ++l) {
    const uint32_t gc = uint32_t(ini + l);
    const uint32_t azar = HashN(semilla, 3000u + gc * 13u);
    std::vector<int>& t = p.cols[size_t(l)].tipos;
    if (largo == 2) {   // caminos de solo rivales grandes: uno se prepara y pelea
      const bool elo = c.rivales == "elo";
      if (l == 0) t = acto == 0 ? std::vector<int>{3, 0} : elo ? std::vector<int>{4, 5} : std::vector<int>{4, 5, 3};
      else if (elo) t = p.ultimoActo ? std::vector<int>{2} : std::vector<int>{0, 0};
      else t = p.ultimoActo || c.en_orden ? std::vector<int>{2} : std::vector<int>{2, 2};
      if (p.nCols == 1) t = {2};   // recorte de prueba
    } else if (l == p.nCols - 1) {
      t = {2};
    } else if (l == 0) {
      t.assign(2 + azar % 2, 0);
    } else if (l == p.nCols - 2 && p.nCols >= 4) {   // ultima parada antes del jefe: siempre hay una tienda por acto
      t = {5, 4};
      baraja(&t, gc);
    } else {
      std::vector<int> otros = {0, 3, 4};
      if (l >= 2) otros.push_back(1);
      if (l >= 3) otros.push_back(5);
      baraja(&otros, 100u + gc);
      otros.resize(std::min<size_t>(otros.size(), 1 + azar % 3));
      t = {0};
      t.insert(t.end(), otros.begin(), otros.end());
      baraja(&t, 200u + gc);
    }
    if (PruebaJefes()) t = {2};
    p.cols[size_t(l)].n = int(t.size());
  }
  // caminos en escalera: de arriba abajo, cada paso baja por un lado, por el otro o por los dos. Todo nodo tiene entrada y
  // salida, y las lineas nunca se cruzan.
  for (int l = 0; l + 1 < p.nCols; ++l) {
    Plan::Col& a = p.cols[size_t(l)];
    const int na = a.n, nb = p.cols[size_t(l + 1)].n;
    a.next.assign(size_t(na), {});
    for (int i = 0, j = 0, k = 0;; ++k) {
      a.next[size_t(i)].push_back(j);
      if (i == na - 1 && j == nb - 1) break;
      const uint32_t h = HashN(semilla, 4000u + uint32_t(ini + l) * 17u + uint32_t(k)) % 3u;
      const bool bi = i < na - 1 && (j == nb - 1 || h != 0), bj = j < nb - 1 && (i == na - 1 || h != 1);
      i += bi;
      j += bj;
    }
  }
  return p;
}

bool ValidarMapa(const EstadoN& e) {
  const Camino c = CaminoDe(e.camino);
  if (e.acto >= NumActos(c)) return false;
  const Plan actual = HacerPlanActo(c, SemM(e), e.acto);
  if (e.piso >= actual.nCols || e.ruta.size() != size_t(actual.nCols)) return false;
  for (int i = 0; i < actual.nCols; ++i) {
    if (e.ruta[size_t(i)] >= actual.cols[size_t(i)].n || (i < e.piso && e.ruta[size_t(i)] < 0))
      return false;
  }

  const size_t n = e.pelea_col.size();
  if (n != e.pelea_slot.size() || n != size_t(e.combates_ganados + (e.fase == 7))) return false;
  const int largo = LargoActo(c), columna = e.acto * largo + e.piso;
  for (size_t i = 0; i < n; ++i) {
    const int col = e.pelea_col[i];
    const bool pendiente = i == size_t(e.combates_ganados);
    if (i > 0 && col <= e.pelea_col[i - 1]) return false;
    if ((pendiente && col != columna) || (!pendiente && col >= columna)) return false;
    const Plan p = HacerPlanActo(c, SemM(e), col / largo);
    const int local = col % largo, slot = e.pelea_slot[i];
    if (local >= p.nCols || slot >= p.cols[size_t(local)].n) return false;
    if (pendiente && e.ruta[size_t(local)] != slot) return false;
    if (p.cols[size_t(local)].tipos[size_t(slot)] > 2) return false;
  }
  return true;
}

std::vector<int> Alcanzables(const Plan& p, const EstadoN& e) {
  std::vector<int> v;
  if (p.nCols <= 0) return v;
  if (e.piso <= 0) {
    for (int s = 0; s < p.cols[0].n; ++s) v.push_back(s);
    return v;
  }
  if (e.piso >= p.nCols) {
    v.push_back(0);
    return v;
  }
  const Plan::Col& prev = p.cols[size_t(e.piso - 1)];
  int chosen = (e.piso - 1 < int(e.ruta.size())) ? e.ruta[size_t(e.piso - 1)] : 0;
  if (chosen < 0 || chosen >= prev.n) chosen = 0;
  v = prev.next[size_t(chosen)];
  if (v.empty())
    for (int s = 0; s < p.cols[size_t(e.piso)].n; ++s) v.push_back(s);
  return v;
}

std::vector<int> EscaleraDe(const Camino& c) {
  if (c.maldicion == "semana") return MaldicionSemana().rivales;
  return c.escalera;
}
void PoolRivales(int jugador, bool anadidos, std::vector<int>* out) {
  out->clear();
  for (int id = 0; id < 42; ++id)
    if (id != jugador && Mod::EsJugable(id) && id != 42 && id != 43) out->push_back(id);
  if (anadidos)
    for (int id : dbz3::roster::HeroRosterIds()) if (id != jugador) out->push_back(id);
}
std::vector<int> CuadroElo(uint32_t semilla, int jugador, bool anadidos) {
  std::vector<int> pool;
  PoolRivales(jugador, anadidos, &pool);
  std::vector<int> cuadro;
  for (int k = 0; k < 4 && !pool.empty(); ++k) {
    const size_t i = HashN(semilla, 600u + uint32_t(k)) % pool.size();
    cuadro.push_back(pool[i]);
    pool.erase(pool.begin() + std::ptrdiff_t(i));
  }
  std::vector<Mod::Puesto> top(64);
  const int nr = Mod::Ranking(top.data(), 64);
  auto elo = [&](int id) {
    for (int i = 0; i < nr; ++i) if (top[size_t(i)].id == id) return top[size_t(i)].elo;
    return 1000;
  };
  std::stable_sort(cuadro.begin(), cuadro.end(), [&](int x, int y) { return elo(x) < elo(y); });
  return cuadro;
}
Maldicion ReglaTramoN(const Camino& c, int f) {
  const int t = f / 5;
  if (t < 1 || c.reglas_tramo.empty() || c.maldicion == "semana") return {};
  return MaldicionDe(c.reglas_tramo[size_t(t - 1) % c.reglas_tramo.size()]);
}

int JefeIdxParaNodo(const EstadoN& e, const Camino& c, uint32_t semilla, int colGlobal, int slot, int total, int tipo) {
  if (tipo != 1 && tipo != 2) return -1;
  std::vector<int> v;   // candidatos: elites o jefes (nunca el propio luchador)
  for (size_t k = 0; k < g_jefes.size(); ++k)
    if (g_jefes[k].elite == (tipo == 1) && (tipo == 1 || g_jefes[k].pj != e.jugador)) v.push_back(int(k));
  if (v.empty()) return -1;
  if (PruebaJefes()) return v[size_t(colGlobal) % v.size()];
  for (int i = int(v.size()) - 1; i > 0; --i)
    std::swap(v[size_t(i)], v[HashN(semilla, 700u + uint32_t(tipo * 40 + i)) % uint32_t(i + 1)]);
  if (tipo == 1) return v[size_t(colGlobal + slot) % v.size()];
  const int acto = colGlobal / LargoActo(c);
  if (c.rivales == "jefes" && !c.escalera.empty()) {   // kumite: los que quedan por vencer, en su orden
    std::vector<int> quedan;
    for (int pj : c.escalera) if (const int k = JefeIdxPorPj(pj); k >= 0 && pj != e.jugador) quedan.push_back(k);
    for (size_t i = 0; i < e.pelea_col.size() && i < e.pelea_slot.size(); ++i)
      if (e.pelea_col[i] < colGlobal && e.pelea_col[i] % 2 == 1 && !quedan.empty())
        quedan.erase(quedan.begin() + std::clamp(e.pelea_slot[i], 0, int(quedan.size()) - 1));
    return quedan.empty() ? v[size_t(acto + slot) % v.size()] : quedan[size_t(slot) % quedan.size()];
  }
  if (c.rivales == "elo") return -1;   // torneo: finalista por Elo, sin regla de jefe
  const bool ultimo = colGlobal == total - 1;
  const char* fijo = "";
  if (c.id == "torre") fijo = ultimo ? "kid_buu" : acto == 0 ? "freezer" : "cell";
  else if (ultimo) fijo = c.id == "abismo" ? "freezer" : c.id == "supervivencia" ? "broly" : c.id == "semana" ? "omega" : "cell";
  const int kf = JefeIdxPorId(fijo);
  if (kf >= 0 && g_jefes[size_t(kf)].pj != e.jugador) return kf;
  return v[size_t(acto) % v.size()];
}

struct Nodo {
  int colGlobal = 0, slot = 0, tipo = 0;
  int rival = 0, escenario = 0, vida = 2000, tiempo = 0, regen = 0;
  int jefeIdx = -1;
  int recompensa = 0;   // 1 carta, 2 carta+reliquia, 3 reliquia+carta rara
};

Nodo NodoDe(const Plan& p, const Camino& c, const EstadoN& e, uint32_t semilla, int localCol, int slot, int f, int total) {
  Nodo n;
  n.colGlobal = p.acto * LargoActo(c) + localCol;
  const Plan::Col& cc = p.cols[size_t(std::clamp(localCol, 0, std::max(0, p.nCols - 1)))];
  n.slot = std::clamp(slot, 0, std::max(1, cc.n) - 1);
  n.tipo = cc.tipos[size_t(std::min(n.slot, cc.n - 1))];
  if (n.tipo >= 3) return n;   // utilidad: sin rival ni bono de combate
  n.jefeIdx = JefeIdxParaNodo(e, c, semilla, n.colGlobal, n.slot, total, n.tipo);
  n.recompensa = n.tipo == 2 ? 3 : (n.tipo == 1 ? 2 : 1);
  const int fv = std::max(0, f);
  // rival
  const bool jefe = n.jefeIdx >= 0 && n.tipo == 2;
  n.rival = -1;
  if (jefe) {
    n.rival = g_jefes[size_t(n.jefeIdx)].pj;
  } else if (n.tipo == 2 && c.rivales == "elo") {
    const std::vector<int> cuadro = CuadroElo(semilla, e.jugador, e.anadidos);
    if (!cuadro.empty()) n.rival = cuadro.back();
  } else if (c.rivales == "escalera") {
    const std::vector<int> esc = EscaleraDe(c);
    if (!esc.empty()) {
      for (size_t d = 0; d < esc.size(); ++d) {
        const int id = esc[(size_t(n.colGlobal) + size_t(n.slot) + d) % esc.size()];
        if (id != e.jugador && Mod::EsJugable(id)) {
          n.rival = id;
          break;
        }
      }
    }
  } else if (c.rivales == "elo") {
    const std::vector<int> cuadro = CuadroElo(semilla, e.jugador, e.anadidos);
    if (!cuadro.empty()) {
      const size_t m = std::max<size_t>(1, cuadro.size() - 1);   // el ultimo es el finalista
      n.rival = cuadro[(size_t(n.colGlobal) + 2 * size_t(n.slot)) % m];   // por filas no se repite nadie
    }
  }
  if (n.rival == e.jugador || !Mod::EsJugable(n.rival)) {
    std::vector<int> pool;
    PoolRivales(e.jugador, e.anadidos, &pool);
    for (int i = int(pool.size()) - 1; i > 0; --i)   // baraja: nadie sale dos veces hasta que han salido todos
      std::swap(pool[size_t(i)], pool[HashN(semilla, 7000u + uint32_t(i)) % uint32_t(i + 1)]);
    if (!pool.empty()) n.rival = pool[size_t(n.colGlobal * 4 + n.slot) % pool.size()];
  }
  if (n.rival == e.jugador || !Mod::EsJugable(n.rival)) {
    for (int id = 0; id < 42; ++id)
      if (id != e.jugador && Mod::EsJugable(id) && id != 42 && id != 43) {
        n.rival = id;
        break;
      }
  }
  // escenario: en el 0 (Torneo Mundial) se pierde por caer del ring; solo toca en el camino Torneo
  const bool ring = c.id == "torneo";
  const uint32_t ne = c.rivales == "escalera" || c.rivales == "jefes" ? uint32_t(n.colGlobal + n.slot)
                                                                      : HashN(semilla, 300u + uint32_t(n.colGlobal * 4 + n.slot));
  n.escenario = ring ? int(ne % 8) : 1 + int(ne % 7);
  // vida
  int base = c.vida0 + c.vida_paso * fv;
  if (n.tipo == 1) base = base * 5 / 4;
  if (jefe) {
    const int v = g_jefes[size_t(n.jefeIdx)].vida;
    if (c.rivales == "jefes") base = v + 250 * fv;                    // Kumite: jefe tras jefe
    else base = std::max(base, n.colGlobal < LargoActo(c) ? v * 3 / 4   // el primer jefe ensena la regla sin ser un muro
                                                          : v + 150 * (fv / 4));
  } else if (n.tipo == 2) base = std::max(base, 4500);
  base += 500 * std::clamp(e.dif, 0, 2);
  if (c.tiempo > 0 && fv % 3 == 2) n.tiempo = c.tiempo;
  if (c.regen > 0 && fv % 3 == 0 && fv > 0) n.regen = c.regen;
  if (c.maldicion == "semana") {
    const Maldicion mal = MaldicionSemana();
    n.tiempo = mal.tiempo;
    n.regen = mal.regen;
  }
  if (const Maldicion m = ReglaTramoN(c, fv); m.regen > 0 && n.regen == 0) n.regen = m.regen;
  if (jefe && c.maldicion != "semana") n.tiempo = n.regen = 0;   // su regla ya es bastante
  n.vida = std::clamp(base, 1000, kNTopeVida);
  return n;
}

// ---- totales de mazo, reliquias y pactos ----
struct Totales {
  int dano_hecho = 0, dano_recibido = 0, ki = 0, recupera = 0, cambio = 0, zeni = 0;
  int dano_jefe = 0, dano_elite = 0, recibido_jefe = 0, recibido_elite = 0;
  int hueco = 0, armadura_rota = 0, cura_jefe = 0, descanso = 0;
  int rival_hp = 0, precio = 0;
  int sellos[4] = {};
  int forma_paso = 0;
  bool mitad = false, fusion = false;
  std::vector<int> caps;
  // condicionales (se evaluan al final con el contexto de la partida)
  int c_vida_baja = 0, c_vida_alta = 0, c_por_caps = 0, c_por_reliquia = 0, c_mazo_corto = 0, c_zeni = 0, c_maldicion = 0,
      c_primer_combate = 0, c_tras_descanso = 0, c_elite_o_jefe = 0, c_por_ki = 0, c_por_cuerpo = 0, c_por_apoyo = 0,
      c_por_evo = 0, c_sin_caps = 0;
  bool tiene_maldicion = false;
  std::vector<motor::Efecto> mot;      // jugadas para el motor del combate
  std::vector<std::string> nombres;    // de quien es cada una (lo que se lee en pantalla al saltar)
  std::vector<int> cats;               // y su esfera
  std::vector<std::string> efes;       // y su icono
};

bool EsMalo(const std::string& efe, int v) {
  if (efe.find('>') != std::string::npos) return v < 0;
  if (v <= 0) {
    if (efe == "dano_hecho" || efe == "vida_max" || efe == "recupera" || efe == "ki" || efe == "cambio" || efe == "zeni" ||
        efe == "dano_jefe" || efe == "dano_elite" || efe == "hueco" || efe == "armadura_rota" || efe == "cura_jefe" ||
        efe == "descanso" || efe == "cura" || efe.rfind("cond_", 0) == 0)
      return v < 0;
    return false;
  }
  if (efe == "dano_recibido" || efe == "recibido_jefe" || efe == "recibido_elite" || efe == "rival_hp" || efe == "precio") return true;
  return false;
}
// Una capsula o una forma no tienen "mas": su valor es cual es, no cuanto. La vida se da al cogerla.
bool Escalable(const std::string& efe) {
  return !efe.empty() && efe != "capsula" && efe != "forma" && efe != "fusion" && efe != "mitad" && efe != "vida_max" && efe != "cura";
}
bool Mejorable(const CartaDef& d) { return Escalable(d.efe) || Escalable(d.efe2); }
int Escalar(const std::string& efe, int v, int niv) {
  if (niv <= 0 || !Escalable(efe)) return v;
  if (EsMalo(efe, v)) return v * std::max(30, 100 - 30 * niv) / 100;
  return v * (100 + 50 * niv) / 100;
}
void AplicarEfe(Totales& t, const std::string& efe, int v) {
  if (efe.empty()) return;
  if (motor::Efecto m; efe.find('>') != std::string::npos) {
    if (!motor::Leer(efe, v, &m)) return;
    m.origen = int(t.nombres.size()) - 1;
    t.mot.push_back(m);
  } else if (efe == "dano_hecho") t.dano_hecho += v;
  else if (efe == "dano_recibido") t.dano_recibido += v;
  else if (efe == "ki") t.ki += v;
  else if (efe == "recupera") t.recupera += v;
  else if (efe == "cambio") t.cambio += v;
  else if (efe == "capsula") {
    if (v > 0 && int(t.caps.size()) < kNCaps) t.caps.push_back(v);
  } else if (efe == "forma") t.forma_paso = std::max(t.forma_paso, v);
  else if (efe == "mitad") t.mitad = true;
  else if (efe == "fusion") t.fusion = true;
  else if (efe == "zeni") t.zeni += v;
  else if (efe == "dano_jefe") t.dano_jefe += v;
  else if (efe == "dano_elite") t.dano_elite += v;
  else if (efe == "recibido_jefe") t.recibido_jefe += v;
  else if (efe == "recibido_elite") t.recibido_elite += v;
  else if (efe == "hueco") t.hueco += v;
  else if (efe == "armadura_rota") t.armadura_rota += v;
  else if (efe == "cura_jefe") t.cura_jefe += v;
  else if (efe == "rival_hp") t.rival_hp += v;
  else if (efe == "precio") t.precio += v;
  else if (efe == "descanso") t.descanso += v;
  else if (efe == "cond_vida_baja") t.c_vida_baja += v;
  else if (efe == "cond_vida_alta") t.c_vida_alta += v;
  else if (efe == "cond_por_caps") t.c_por_caps += v;
  else if (efe == "cond_por_reliquia") t.c_por_reliquia += v;
  else if (efe == "cond_mazo_corto") t.c_mazo_corto += v;
  else if (efe == "cond_zeni") t.c_zeni += v;
  else if (efe == "cond_maldicion") t.c_maldicion += v;
  else if (efe == "cond_primer_combate") t.c_primer_combate += v;
  else if (efe == "cond_tras_descanso") t.c_tras_descanso += v;
  else if (efe == "cond_elite_o_jefe") t.c_elite_o_jefe += v;
  else if (efe == "cond_por_ki") t.c_por_ki += v;
  else if (efe == "cond_por_cuerpo") t.c_por_cuerpo += v;
  else if (efe == "cond_por_apoyo") t.c_por_apoyo += v;
  else if (efe == "cond_por_evo") t.c_por_evo += v;
  else if (efe == "cond_sin_caps") t.c_sin_caps += v;
}

const char* CategoriaNombre(int c);   // rogue_nuevo_ui.inl
void EmblemaN(ImDrawList* dl, ImVec2 c, float r, int cat, const std::string& efe);   // idem; cat 4 = reliquia, pacto o maldicion
Totales CalcularTotales(const EstadoN& e) {
  Totales t;
  for (const CartaMazo& cm : e.mazo) {
    const CartaDef* d = CartaDe(cm.id);
    if (!d) continue;
    t.nombres.push_back(S7(d->nom));
    t.cats.push_back(d->maldita ? 4 : d->cat);
    t.efes.push_back(d->efe);
    if (d->maldita) t.tiene_maldicion = true;
    else t.sellos[std::clamp(d->cat, 0, 3)] += 1;
    if (d->efe == "sello") t.sellos[std::clamp(d->cat, 0, 3)] += std::max(0, Escalar(d->efe, d->val, cm.niv));
    else AplicarEfe(t, d->efe, Escalar(d->efe, d->val, cm.niv));
    if (!d->efe2.empty()) {
      if (d->efe2 == "sello") t.sellos[std::clamp(d->cat, 0, 3)] += std::max(0, Escalar(d->efe2, d->val2, cm.niv));
      else AplicarEfe(t, d->efe2, Escalar(d->efe2, d->val2, cm.niv));
    }
  }
  for (const std::string& id : e.reliquias) {
    const ReliquiaDef* r = ReliquiaDe(id);
    if (!r) continue;
    t.nombres.push_back(S7(r->nom));
    t.cats.push_back(4);
    t.efes.push_back(r->efe);
    AplicarEfe(t, r->efe, r->val);
    AplicarEfe(t, r->efe2, r->val2);
  }
  for (const std::string& id : e.pactos) {
    const PactoDef* p = PactoDe(id);
    if (!p) continue;
    t.nombres.push_back(S7(p->nom));
    t.cats.push_back(4);
    t.efes.push_back(p->efe);
    AplicarEfe(t, p->efe, p->val);
    AplicarEfe(t, p->efe2, p->val2);
  }
  // sinergias por sello (2 / 4 / 6): tambien son jugadas.
  struct Sello { int cat, n; const char* efe; int val; };
  static const Sello kSellos[] = {
      {0, 2, "tecnica>ki", 15}, {0, 4, "tecnica>furia", 30}, {0, 6, "si_killeno>fuerza", 40},
      {1, 2, "bloqueo>escudo", 150}, {1, 4, "calma>escudo", 250}, {1, 6, "si_escudo>fuerza", 30},
      {2, 2, "tele>ki", 15}, {2, 4, "esquiva>furia", 30}, {2, 4, "tele>furia", 30}, {2, 6, "tele>kirival", 25},
      {3, 2, "forma>vida", 8}, {3, 4, "si_forma>fuerza", 20}, {3, 6, "si_hiper>aguante", 30}, {3, 6, "hiper>vida", 10}};
  for (const Sello& x : kSellos) {
    if (t.sellos[x.cat] < x.n) continue;
    t.nombres.push_back(std::string(CategoriaNombre(x.cat)) + " x" + Num(x.n));
    t.cats.push_back(x.cat);
    t.efes.push_back(x.efe);
    AplicarEfe(t, x.efe, x.val);
  }
  if (int(t.caps.size()) > kNCaps) t.caps.resize(kNCaps);
  // condicionales de partida
  const int nCaps = int(t.caps.size());
  if (e.vida * 2 <= e.vida_max) t.dano_hecho += t.c_vida_baja;
  if (e.vida >= e.vida_max) t.dano_hecho += t.c_vida_alta;
  t.dano_hecho += t.c_por_caps * nCaps;
  t.dano_hecho += t.c_por_reliquia * int(e.reliquias.size());
  if (e.mazo.size() <= 6) t.dano_hecho += t.c_mazo_corto;
  if (e.zeni >= 100) t.dano_hecho += t.c_zeni;
  if (t.tiene_maldicion) t.dano_hecho += t.c_maldicion;
  if (e.combates_ganados == 0) t.dano_hecho += t.c_primer_combate;
  if (e.ultimo_tipo == 4 || e.ultimo_tipo == 5) t.dano_hecho += t.c_tras_descanso;
  t.dano_hecho += t.c_por_ki * t.sellos[0] + t.c_por_cuerpo * t.sellos[1] + t.c_por_apoyo * t.sellos[2] + t.c_por_evo * t.sellos[3];
  if (nCaps == 0) t.dano_hecho += t.c_sin_caps;
  return t;
}

void AplicarInmediato(const std::string& efe, int v, int* vida, int* vida_max) {
  if (efe == "vida_max" && vida_max) {
    *vida_max = std::clamp(*vida_max + v, 500, kNTopeVida);
    if (vida) *vida = std::clamp(*vida + std::max(0, v), 1, *vida_max);
  } else if (efe == "cura" && vida && vida_max) {
    *vida = std::clamp(*vida + v, 1, *vida_max);
  }
}
void AplicarInmediatoCarta(const CartaDef& d, int* vida, int* vida_max) {
  AplicarInmediato(d.efe, d.val, vida, vida_max);
  if (!d.efe2.empty()) AplicarInmediato(d.efe2, d.val2, vida, vida_max);
}
void DarCarta(EstadoN& e, const std::string& id, int* vida, int* vida_max) {
  const CartaDef* d = CartaDe(id);
  if (!d) return;
  e.mazo.push_back({id, 0});
  AplicarInmediatoCarta(*d, vida, vida_max);
  REXLOG_INFO("dbz3 rogue: rework: carta {} (mazo {})", id, e.mazo.size());
}
void DarReliquia(EstadoN& e, const std::string& id, int* vida, int* vida_max) {
  if (!ReliquiaDe(id)) return;
  if (std::find(e.reliquias.begin(), e.reliquias.end(), id) != e.reliquias.end()) return;
  e.reliquias.push_back(id);
  const ReliquiaDef* r = ReliquiaDe(id);
  AplicarInmediato(r->efe, r->val, vida, vida_max);
  AplicarInmediato(r->efe2, r->val2, vida, vida_max);
  REXLOG_INFO("dbz3 rogue: rework: reliquia {} (total {})", id, e.reliquias.size());
}
void DarPacto(EstadoN& e, const std::string& id, int* vida, int* vida_max) {
  if (!PactoDe(id)) return;
  if (std::find(e.pactos.begin(), e.pactos.end(), id) != e.pactos.end()) return;
  e.pactos.push_back(id);
  const PactoDef* p = PactoDe(id);
  AplicarInmediato(p->efe, p->val, vida, vida_max);
  AplicarInmediato(p->efe2, p->val2, vida, vida_max);
  REXLOG_INFO("dbz3 rogue: rework: pacto {} (total {})", id, e.pactos.size());
}

// ---- ofertas ----
int CopiasEnMazo(const EstadoN& e, const std::string& id) {
  int n = 0;
  for (const CartaMazo& c : e.mazo) if (c.id == id) ++n;
  return n;
}
std::vector<std::string> OfertaCartas(const EstadoN& e, int seedIdx, int n, int rarezaMin) {
  std::vector<std::string> pool;
  for (const CartaDef& d : g_cartas) {
    if (d.maldita || d.max >= 90) continue;
    if (d.rareza < rarezaMin) continue;
    if (CopiasEnMazo(e, d.id) >= d.max) continue;
    const int w = std::max(1, 4 - d.rareza);
    for (int k = 0; k < w; ++k) pool.push_back(d.id);
  }
  const uint32_t s = HashN(SemM(e), uint32_t(seedIdx) * 2654435761u + 17u);
  for (int i = int(pool.size()) - 1; i > 0; --i) {
    const uint32_t j = HashN(s, uint32_t(i)) % uint32_t(i + 1);
    std::swap(pool[size_t(i)], pool[size_t(j)]);
  }
  std::vector<std::string> out;
  for (const std::string& id : pool) {
    if (std::find(out.begin(), out.end(), id) != out.end()) continue;
    out.push_back(id);
    if (int(out.size()) >= n) break;
  }
  return out;
}
std::vector<std::string> OfertaReliquias(const EstadoN& e, int seedIdx, int n) {
  std::vector<std::string> pool;
  for (const ReliquiaDef& r : g_reliquias) {
    if (std::find(e.reliquias.begin(), e.reliquias.end(), r.id) != e.reliquias.end()) continue;
    if (!r.abre_jefe.empty() && std::find(g_vencidos.begin(), g_vencidos.end(), r.abre_jefe) == g_vencidos.end()) continue;
    const int w = std::max(1, 4 - r.rareza);
    for (int k = 0; k < w; ++k) pool.push_back(r.id);
  }
  const uint32_t s = HashN(SemM(e), uint32_t(seedIdx) * 2246822519u + 12345u);
  for (int i = int(pool.size()) - 1; i > 0; --i) {
    const uint32_t j = HashN(s, uint32_t(i)) % uint32_t(i + 1);
    std::swap(pool[size_t(i)], pool[size_t(j)]);
  }
  std::vector<std::string> out;
  for (const std::string& id : pool) {
    if (std::find(out.begin(), out.end(), id) != out.end()) continue;
    out.push_back(id);
    if (int(out.size()) >= n) break;
  }
  return out;
}
std::string CartaAleatoria(const EstadoN& e, int seedIdx) {
  const std::vector<std::string> o = OfertaCartas(e, seedIdx, 1, 0);
  return o.empty() ? (g_cartas.empty() ? std::string() : g_cartas[0].id) : o[0];
}
std::string ReliquiaAleatoria(const EstadoN& e, int seedIdx) {
  const std::vector<std::string> o = OfertaReliquias(e, seedIdx, 1);
  return o.empty() ? std::string() : o[0];
}
std::string PactoAleatorio(const EstadoN& e, int seedIdx) {
  std::vector<std::string> pool;
  for (const PactoDef& p : g_pactos)
    if (std::find(e.pactos.begin(), e.pactos.end(), p.id) == e.pactos.end()) pool.push_back(p.id);
  if (pool.empty()) return {};
  return pool[HashN(SemM(e), uint32_t(seedIdx) * 977u + 31u) % pool.size()];
}
std::string MaldicionAleatoria(const EstadoN& e, int seedIdx) {
  std::vector<std::string> pool;
  for (const CartaDef& c : g_cartas)
    if (c.maldita) pool.push_back(c.id);
  if (pool.empty()) return {};
  return pool[HashN(SemM(e), uint32_t(seedIdx) * 313u + 7u) % pool.size()];
}

// ---- inicializar / sincronizar ----
void InicializarEstado(const Partida& partida, const std::string& camino, int dif, int64_t id) {
  if (!g_datos_leidos) CargarDatos();
  const Camino c = CaminoDe(camino);
  const int total = TotalColumnas(c);
  g_e = EstadoN{};
  g_e.activo = true;
  g_e.semilla = partida.semilla;
  g_e.id_partida = id;
  g_e.anadidos = Mod::Anadidos();
  if (const char* t = std::getenv("DBZ3_TEST_ROGUE_SEMILLA")) g_e.mapa_semilla = uint32_t(std::strtoul(t, nullptr, 10));
  g_e.camino = camino;
  g_e.jugador = partida.jugador;
  g_e.traje = partida.traje;
  g_e.dif = dif;
  g_e.vida_max = std::clamp(partida.vida_max, kVidaMinNueva, kNTopeVida);
  g_e.vida = std::clamp(partida.vida, 1, g_e.vida_max);
  static const char* kIni[] = {"golpe_basico", "golpe_basico", "guardia_basica", "guardia_basica", "ki_basico"};
  for (const char* id : kIni)
    if (CartaDe(id)) g_e.mazo.push_back({id, 0});
  if (g_e.mazo.empty() && !g_cartas.empty()) g_e.mazo.push_back({g_cartas[0].id, 0});
  if (CartaInicialActiva(partida.semilla)) {   // ventaja de Kami: una carta comun mas
    for (const std::string& id : OfertaCartas(g_e, 77, 99, 0))
      if (CartaDe(id)->rareza == 1) {
        g_e.mazo.push_back({id, 0});
        break;
      }
  }
  std::vector<std::string> ini;
  for (const ReliquiaDef& r : g_reliquias) if (r.inicial) ini.push_back(r.id);
  if (ini.empty())
    for (const ReliquiaDef& r : g_reliquias) ini.push_back(r.id);
  const uint32_t sm = SemM(g_e);
  if (!ini.empty()) g_e.reliquias.push_back(ini[HashN(sm, 901) % ini.size()]);
  const Plan p0 = HacerPlanActo(c, sm, 0);
  g_e.acto = 0;
  g_e.ruta.assign(size_t(p0.nCols), -1);
  g_e.combates_ganados = 0;
  REXLOG_INFO("dbz3 rogue: rework: partida nueva camino {} ({} columnas, {} actos), luchador {}, semilla {}, mazo {}, reliquia {}",
              g_e.camino, total, NumActos(c), partida.jugador, partida.semilla, g_e.mazo.size(),
              g_e.reliquias.empty() ? std::string("ninguna") : g_e.reliquias[0]);
}

bool Asegurar(const Partida& p, const std::string& camino, int dif) {
  return g_e.activo && MismaPartida(g_e, p, camino, dif, g_id_partida);
}

// R1 confirma la victoria en rogue.toml antes de abrir y guardar su premio.
// Solo esa victoria pendiente, ya confirmada y con el nodo elegido, se puede recuperar.
bool VictoriaPendiente(const EstadoN& e, int ganados) {
  return e.fase == 7 && ganados == e.combates_ganados + 1 &&
         e.pelea_col.size() == size_t(ganados) && e.pelea_slot.size() == size_t(ganados) &&
         e.pelea_col.back() < TotalColumnas(CaminoDe(e.camino)) - 1;
}

bool PuedeGuardar(const Partida& p, const std::string& camino, int dif) {
  return Asegurar(p, camino, dif) &&
         (p.ganados == g_e.combates_ganados || VictoriaPendiente(g_e, p.ganados));
}

// ---- combates ----
Mod::Pelea PeleaDe(const Nodo& n, const Totales& tot) {
  Mod::Pelea x;
  x.rival = n.rival;
  x.escenario = n.escenario;
  x.vida = std::clamp(n.vida * (100 + tot.rival_hp) / 100, 1000, kNTopeVida);
  x.tiempo = n.tiempo;
  x.regen = n.regen;
  return x;
}
std::vector<Mod::Pelea> PeleasNuevas(const Partida& partida, const std::string& camino, int dif) {
  if (!Asegurar(partida, camino, dif)) return {};
  Camino c = CaminoDe(g_e.camino);
  const uint32_t sm = SemM(g_e);
  const int total = TotalColumnas(c);
  const Totales tot = CalcularTotales(g_e);
  std::vector<int> pool;
  PoolRivales(g_e.jugador, g_e.anadidos, &pool);
  std::vector<Mod::Pelea> v;
  v.reserve(size_t(total));
  for (int f = 0; f < total; ++f) {
    Mod::Pelea x;
    if (f < int(g_e.pelea_col.size()) && f < int(g_e.pelea_slot.size())) {
      const int colG = g_e.pelea_col[size_t(f)];
      const int slot = g_e.pelea_slot[size_t(f)];
      const int acto = colG / LargoActo(c), local = colG % LargoActo(c);
      const Plan p = HacerPlanActo(c, sm, acto);
      if (local < p.nCols) {
        v.push_back(PeleaDe(NodoDe(p, c, g_e, sm, local, slot, f, total), tot));
        continue;
      }
    }
    x.rival = pool.empty() ? 0 : pool[HashN(sm, 250u + uint32_t(f)) % pool.size()];
    x.escenario = 1;
    x.vida = 2000;
    v.push_back(x);
  }
  if (!v.empty()) REXLOG_INFO("dbz3 rogue: rework: {} peleas posibles (acto {} de {}, piso {}), mazo {} cartas", v.size(),
                              g_e.acto + 1, NumActos(c), g_e.piso + 1, g_e.mazo.size());
  return v;
}

// ---- motor del combate: lo prepara ReglasNuevas y lo mueve modos.cpp cada fotograma (MotorCuadro). Candado propio: el
// combate llega con el de modos.cpp puesto y no puede esperar al de rogue ----
struct Combate {
  motor::Motor m;
  std::vector<std::string> nombres;
  std::vector<int> cats;
  std::vector<std::string> efes;
  std::string jefe[2];   // regla visible, antes y despues de media vida
  Mod::Reglas base;
  std::string piso;      // "3/7"
  bool regla_vista = false;   // ya se apunto en el registro que su regla actua en esta fase
};
std::mutex g_mm;
Combate g_prep, g_vivo;
uint32_t g_vivo_id = 0;

Mod::Reglas ReglasDelNodo(int ganados) {
  Camino c = CaminoDe(g_e.camino);
  const uint32_t sm = SemM(g_e);
  const int total = TotalColumnas(c);
  Mod::Reglas g;
  if (ganados < 0 || ganados >= total || ganados >= int(g_e.pelea_col.size()) || ganados >= int(g_e.pelea_slot.size())) {
    return g;
  }
  const int colG = g_e.pelea_col[size_t(ganados)];
  const int slot = g_e.pelea_slot[size_t(ganados)];
  const Plan p = HacerPlanActo(c, sm, colG / LargoActo(c));
  const int local = colG % LargoActo(c);
  if (local >= p.nCols) return g;
  const Nodo n = NodoDe(p, c, g_e, sm, local, slot, ganados, total);
  const Totales t = CalcularTotales(g_e);
  int hecho = 100 + t.dano_hecho;
  int rec = 100 + t.dano_recibido + 20 * std::clamp(g_e.dif, 0, 2) + RivalPega(c, colG);
  if (n.tipo == 2) {
    hecho += t.dano_jefe + t.c_elite_o_jefe;
    rec += t.recibido_jefe;
  } else if (n.tipo == 1) {
    hecho += t.dano_elite + t.c_elite_o_jefe;
    rec += t.recibido_elite;
  }
  int ki = t.ki, armadura = 0;
  if (c.maldicion == "semana") {
    const Maldicion m = MaldicionSemana();
    ki += m.ki;
    rec = rec * m.recibido / 100;
    armadura = std::max(armadura, m.armadura);
  }
  if (const Maldicion m = ReglaTramoN(c, ganados); !m.id.empty()) {
    ki += m.ki;
    rec = rec * m.recibido / 100;
    armadura = std::max(armadura, m.armadura);
  }
  g.dano_hecho = std::clamp(hecho, 10, 300);
  g.dano_recibido = std::clamp(rec, 40, 300);
  g.ki_drena = -ki;
  g.armadura = std::max(0, armadura - t.armadura_rota);
  const Evolucion ev = EvolucionDe(g_e.jugador, t.forma_paso, t.fusion);
  g.forma1 = ev.forma;
  std::vector<int> caps(ev.caps.begin(), ev.caps.end());
  for (int cap : t.caps) caps.push_back(cap);
  std::vector<int> uniq;
  for (int cap : caps)
    if (std::find(uniq.begin(), uniq.end(), cap) == uniq.end()) uniq.push_back(cap);
  g.ncaps = std::min<int>(int(uniq.size()), kNCaps);
  for (int i = 0; i < g.ncaps; ++i) g.caps[i] = uniq[size_t(i)];
  std::lock_guard<std::mutex> lk(g_mm);
  g_prep = Combate{};
  g_prep.base = g;
  g_prep.piso = Num(colG + 1) + "/" + Num(total);
  g_prep.m.efectos = t.mot;
  g_prep.nombres = t.nombres;
  g_prep.cats = t.cats;
  g_prep.efes = t.efes;
  if (n.jefeIdx >= 0) {
    const JefeDef& j = g_jefes[size_t(n.jefeIdx)];
    motor::Jefe& mj = g_prep.m.jefe;
    mj.hay = true;
    for (int k = 0; k < 2; ++k) {
      mj.armadura[k] = std::max(0, j.armadura[k] - t.armadura_rota);
      mj.abre[k] = motor::SucesoDe(j.abre[k]);
      mj.abre_s[k] = j.abre_s[k] + t.hueco;
      for (const std::string& s : j.trucos[k]) {
        const size_t i = s.find(':');
        motor::Efecto x;
        if (motor::Leer(s.substr(0, i), i == std::string::npos ? 0 : std::atoi(s.c_str() + i + 1), &x)) mj.trucos[k].push_back(x);
      }
      g_prep.jefe[k] = S7(j.nom);
    }
  }
  return g;
}

Mod::Reglas ReglasNuevas(const Partida& partida, const std::string& camino, int dif, int ganados) {
  return Asegurar(partida, camino, dif) ? ReglasDelNodo(ganados) : Mod::Reglas{};
}

int VidaAlGanarNueva(const Partida& partida, const std::string& camino, int dif, int ganados) {
  if (!Asegurar(partida, camino, dif)) return 0;
  Camino c = CaminoDe(g_e.camino);
  if (c.vida == "llena") return 9000;
  const Totales t = CalcularTotales(g_e);
  const int f = ganados - 1;
  bool jefe = false;
  Camino c2 = c;
  const uint32_t sm = SemM(g_e);
  const int total = TotalColumnas(c2);
  if (f >= 0 && f < int(g_e.pelea_col.size())) {
    const int colG = g_e.pelea_col[size_t(f)];
    const int slot = f < int(g_e.pelea_slot.size()) ? g_e.pelea_slot[size_t(f)] : 0;
    const Plan p = HacerPlanActo(c2, sm, colG / LargoActo(c2));
    const int local = colG % LargoActo(c2);
    if (local < p.nCols) jefe = NodoDe(p, c2, g_e, sm, local, slot, f, total).tipo == 2;
  }
  if (jefe) return c2.cura_jefe - 300 + t.cura_jefe;
  return c2.cura - 300 + t.recupera;
}

void CompletarPelea(EstadoN& e) {
  Camino c = CaminoDe(e.camino);
  const uint32_t sm = SemM(e);
  const int total = TotalColumnas(c);
  const int f = e.combates_ganados;
  const int colG = e.pelea_col[size_t(f)];
  const int slot = e.pelea_slot[size_t(f)];
  const int acto = colG / LargoActo(c), local = colG % LargoActo(c);
  const Plan p = HacerPlanActo(c, sm, acto);
  const Nodo n = NodoDe(p, c, e, sm, local, slot, f, total);
  const Totales t = CalcularTotales(e);
  int zeni = (n.tipo == 2 ? 140 + 20 * f : n.tipo == 1 ? 80 + 12 * f : 35 + 8 * f) + t.zeni;
  zeni = std::max(0, zeni);
  e.zeni += zeni;
  if (n.tipo == 2) ++e.jefes;
  e.combates_ganados = f + 1;
  e.ultimo_tipo = n.tipo;
  // avanzar columna (y de acto si era la ultima del acto)
  if (local + 1 >= p.nCols) {
    if (!p.ultimoActo && e.acto + 1 < NumActos(c)) {
      ++e.acto;
      const Plan np = HacerPlanActo(c, sm, e.acto);
      e.piso = 0;
      e.ruta.assign(size_t(np.nCols), -1);
      e.mapa_cursor = 0;
    } else {
      e.piso = p.nCols;
    }
  } else {
    e.piso = local + 1;
  }
  e.premio = n.tipo == 2 ? 3 : (n.tipo == 1 ? 2 : 1);
  e.premio_carta_hecha = false;
  e.premio_usados = 0;
  e.premio_rerolls = 1 + t.cambio + e.cambios_extra + CambiosExtra();
  const int rarezaMin = n.tipo >= 1 ? 2 : 0;
  e.oferta_cartas = OfertaCartas(e, 9000 + f * 131, 3, rarezaMin);
  if (rarezaMin > 0 && e.oferta_cartas.size() < 2) e.oferta_cartas = OfertaCartas(e, 9000 + f * 131 + 7, 3, 0);
  e.oferta_reliquias.clear();
  if (e.premio >= 2) e.oferta_reliquias = OfertaReliquias(e, 9500 + f * 57, 2);
  if (n.tipo == 2 && n.jefeIdx >= 0) {   // primera vez que cae este jefe: su reliquia se abre y sale ya en el premio
    const std::string& id = g_jefes[size_t(n.jefeIdx)].id;
    if (std::find(g_vencidos.begin(), g_vencidos.end(), id) == g_vencidos.end()) {
      g_vencidos.push_back(id);
      for (const ReliquiaDef& r : g_reliquias) {
        if (r.abre_jefe != id) continue;
        e.oferta_reliquias.insert(e.oferta_reliquias.begin(), r.id);
        REXLOG_INFO("dbz3 rogue: rework: jefe {} vencido por primera vez: se abre la reliquia {}", id, r.id);
      }
      if (e.oferta_reliquias.size() > 2) e.oferta_reliquias.resize(2);
    }
  }
  e.premio_cursor = int(std::min<size_t>(1, e.oferta_cartas.empty() ? 0 : e.oferta_cartas.size() - 1));
  e.fase = 1;
  REXLOG_INFO("dbz3 rogue: rework: pelea {} ganada ({}, rival {}), +{} Zenie (total {}), premio {}, oferta {} cartas {} reliquias",
              f + 1, n.tipo == 2 ? "jefe" : n.tipo == 1 ? "elite" : "combate", n.rival, zeni, e.zeni, e.premio,
              e.oferta_cartas.size(), e.oferta_reliquias.size());
}

}  // namespace nuevo
