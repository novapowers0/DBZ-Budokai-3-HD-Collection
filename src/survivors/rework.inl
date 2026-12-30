// Rework 1.5.8 de Dragon Survivors (Config::rework): datos, esquive, tecnica firma, rasgos, reglas de mapa, guion por minuto, Esferas,
// pactos, deseos y dos jefes. Lo incluye juego.cpp al final (usa sus ayudantes). Contrato de los datos: MODOS_2512/S1/rework/ESQUEMA.md.
namespace {
constexpr Nombre kRasgos[] = {{"justo", 1}, {"racha", 2}, {"quieto", 3}, {"furia", 4}, {"remate", 5}, {"corte", 6}, {"sangre", 7}, {"agotado", 8},
                              {"generador", 9}, {"venganza", 10}, {"cadena", 11}, {"doble", 12}, {"campeon", 13}, {"crece", 14},
                              {"telequinesia", 15}, {"impulso", 16}};
constexpr Nombre kFirmas[] = {{"rayo", 1}, {"bomba", 2}, {"destello", 3}, {"sacrificio", 4}, {"embestida", 5}, {"fantasmas", 6}, {"escudo", 7}, {"congela", 8}, {"disco", 9}, {"barrido", 10}};
constexpr Nombre kReglas[] = {{"ring", 1}, {"viento", 2}, {"altares", 3}, {"hielo", 4}, {"nave", 5}, {"namek", 6}};
constexpr Nombre kMomentos[] = {{"enjambre", 0}, {"cerco", 1}, {"meteoros", 2}, {"elite", 3}, {"muro", 4}, {"zona", 5}, {"caza", 6}, {"esfera", 7}};
constexpr Nombre kDeseos[] = {{"poder", 0}, {"inmortal", 1}, {"riqueza", 2}, {"tecnica", 3}, {"purga", 4}, {"rival", 5}};
constexpr float kDesliza = 0.15f;                       // s que tarda en recorrer el esquive (el resto de 'inv' ya se puede andar)
constexpr float kLargoFirma = 15.0f, kTickFirma = 0.1f, kVueltasBarrido = 2;
constexpr float kFaseRing[3] = {3, 7, 11};              // minutos en que el ring se cierra
constexpr float kRacha = 0.6f;   // tope del dano por racha

template <class T, class F>
int Indice(const std::vector<T>& v, const std::string& id, F&& campo) {
  for (size_t i = 0; i < v.size(); ++i) if (campo(v[i]) == id) return int(i);
  return -1;
}
constexpr auto kId = [](const auto& d) -> const std::string& { return d.id; };
}  // namespace

bool CargarRework(const std::string& ruta, Datos* d, std::string* error) {
  toml::table raiz;
  try {
    raiz = toml::parse_file(ruta);
  } catch (const toml::parse_error& e) {
    *error = ruta + ": " + std::string(e.description()) + "\n";
    return false;
  }
  std::string err;
  bool ok = true;
  Lector l{"rework", &err};
  DefRework r;
  auto falla = [&](const std::string& q) { err += l.pre + ": " + q + "\n", ok = false; };
  auto elige = [&](const auto& tabla, const std::string& s) {
    const int k = Buscar(tabla, s);
    if (k < 0) falla("valor desconocido '" + s + "'");
    return k < 0 ? 0 : k;
  };
  auto cada = [&](const char* k, auto&& f) {
    if (const toml::array* a = raiz[k].as_array())
      for (const toml::node& n : *a) if (const toml::table* t = n.as_table()) l.pre = std::string(k) + " '" + l.S(*t, "id", l.S(*t, "mapa").c_str()) + "'", f(*t);
  };
  if (const toml::table* t = raiz["horda"].as_table()) {
    l.pre = "horda";
    const struct { const char* k; float* v; } filas[] = {{"vida", r.vida}, {"ritmo", r.ritmo}, {"dano", r.dano}};
    for (const auto& f : filas) {
      const std::vector<float> v = l.Numeros(*t, f.k);
      if (v.size() != 15) falla(std::string("'") + f.k + "' debe tener 15 valores");
      else std::copy(v.begin(), v.end(), f.v);
    }
  }
  if (const toml::table* t = raiz["esquive"].as_table())
    l.pre = "esquive", r.esq_cada = std::fmax(0.3f, l.F(*t, "cada", r.esq_cada)), r.esq_dist = l.F(*t, "dist", r.esq_dist),
    r.esq_inv = std::fmax(kDesliza, l.F(*t, "inv", r.esq_inv)), r.esq_ki = l.F(*t, "ki_justo", r.esq_ki);

  r.luchadores.resize(d->personajes.size());
  size_t vistos = 0;
  cada("luchador", [&](const toml::table& t) {
    const int i = Indice(d->personajes, l.S(t, "id"), kId);
    if (i < 0) return falla("no es un [[personaje]]");
    DefLuchador& u = r.luchadores[size_t(i)];
    u.rasgo = Rasgo(elige(kRasgos, l.S(t, "rasgo"))), u.v = l.F(t, "rasgo_v", 0);
    u.txt = {l.S(t, "rasgo_es"), l.S(t, "rasgo_en"), l.S(t, "pega_es"), l.S(t, "pega_en")};
    u.firma = Firma(elige(kFirmas, l.S(t, "firma")));
    u.fx = Indice(d->tecnicas, l.S(t, "firma_fx"), kId);
    if (u.fx < 0) falla("firma_fx desconocida"), u.fx = 0;
    u.dano = l.F(t, "firma_dano", u.dano), u.area = l.F(t, "firma_area", u.area);
    u.dura = std::fmax(0.2f, l.F(t, "firma_dura", u.dura)), u.ki = std::clamp(l.F(t, "firma_ki", u.ki), 0.05f, 1.0f);
    u.firma_es = l.S(t, "firma_es"), u.firma_en = l.S(t, "firma_en", u.firma_es.c_str());
    ++vistos;
  });
  l.pre = "luchadores";
  if (vistos < d->personajes.size()) falla("falta alguno");

  r.mapas.resize(d->escenarios.size());
  vistos = 0;
  cada("mapa", [&](const toml::table& t) {
    const int i = Indice(d->escenarios, l.S(t, "id"), kId);
    if (i < 0) return falla("no es un [[escenario]]");
    DefMapa& m = r.mapas[size_t(i)];
    m.regla = Regla(elige(kReglas, l.S(t, "regla")));
    m.a = l.F(t, "a", 0), m.b = l.F(t, "b", 0), m.c = l.F(t, "c", 0), m.d = l.F(t, "d", 0);
    l.Textos_(t, &m.txt);
    m.jefe_medio = Indice(d->jefes, l.S(t, "jefe_medio"), kId), m.jefe_medio_min = l.F(t, "jefe_medio_min", m.jefe_medio_min);
    m.jefe_final_vida = std::clamp(l.F(t, "jefe_final_vida", 1), 0.1f, 10.0f);
    if (m.jefe_medio < 0) falla("jefe_medio desconocido"), m.jefe_medio = 0;
    ++vistos;
  });
  l.pre = "mapas";
  if (vistos < d->escenarios.size()) falla("falta alguno");
  cada("momento", [&](const toml::table& t) {
    const int i = Indice(d->escenarios, l.S(t, "mapa"), kId);
    if (i < 0) return falla("mapa desconocido");
    DefMomento m;
    m.minuto = l.F(t, "minuto", 0), m.tipo = Momento(elige(kMomentos, l.S(t, "tipo"))), m.n = std::clamp(l.I(t, "n", 1), 1, 200);
    const std::string e = l.S(t, "enemigo");
    if (!e.empty() && (m.enemigo = Indice(d->enemigos, e, kId)) < 0) falla("enemigo desconocido '" + e + "'");
    if (m.tipo == Momento::Caza && m.enemigo < 0) falla("caza sin enemigo");
    m.es = l.S(t, "es"), m.en = l.S(t, "en", m.es.c_str());
    r.mapas[size_t(i)].momentos.push_back(m);
  });
  for (DefMapa& m : r.mapas) {
    std::stable_sort(m.momentos.begin(), m.momentos.end(), [](const DefMomento& a, const DefMomento& b) { return a.minuto < b.minuto; });
    if (m.momentos.size() > size_t(kMaxMomentos)) m.momentos.resize(size_t(kMaxMomentos)), err += "momentos: sobran\n";
  }
  cada("pacto", [&](const toml::table& t) {
    DefPacto p;
    l.Textos_(t, &p.txt);
    p.bien = Efecto(elige(kEfectos, l.S(t, "bien"))), p.mal = Efecto(elige(kEfectos, l.S(t, "mal")));
    p.bien_v = l.F(t, "bien_v", 0), p.mal_v = l.F(t, "mal_v", 0);
    r.pactos.push_back(p);
  });
  cada("deseo", [&](const toml::table& t) {
    DefDeseo q;
    l.Textos_(t, &q.txt);
    q.id = IdDeseo(elige(kDeseos, l.S(t, "id"))), q.v = l.F(t, "v", 0);
    r.deseos.push_back(q);
  });
  l.pre = "elecciones";
  if (r.pactos.size() < 2 || r.deseos.empty()) falla("hacen falta 2 pactos y 1 deseo");
  if (ok) {   // iconos nativos: res/mejoras/iconos/n_*.png los da arte_nativo.txt
    for (auto& q : d->tecnicas) q.icono = "n_" + q.id;
    for (auto& q : d->pasivas) q.icono = "n_p_" + q.id;
    for (auto& q : d->mejoras) q.icono = "n_m_" + q.id;
  }
  if (ok) d->rework = std::move(r);
  *error = err;
  return ok;
}

// ---------------------------------------------------------------- numeros
float Juego::Horda_(const float* m) const {
  const float t = std::clamp(Minuto(), 0.0f, 14.0f);
  const int k = std::min(int(t), 13);
  return m[k] + (m[k + 1] - m[k]) * (t - float(k));
}

float Juego::MultRework_(Efecto e) const {
  const DefLuchador& u = Luchador();
  float s = rw.perm[int(e)];
  if (e == Efecto::Armadura && u.rasgo == Rasgo::Remate) s -= 0.25f;   // Krilin, fragil
  if (e != Efecto::Dano) return s;
  if (Mapa().regla == Regla::Altares && rw.activo > 0) s += Mapa().d;
  switch (u.rasgo) {
    case Rasgo::Racha: return s - 0.15f + std::fmin(kRacha, u.v * float(racha));
    case Rasgo::Furia: return s + (jugador.vida < 0.35f * jugador.vida_max ? u.v : -0.10f);
    case Rasgo::Venganza: return s - 0.15f + u.v * float(rw.venganza);
    case Rasgo::Doble: return s - 0.10f;
    case Rasgo::Campeon: return s - 0.25f;
    case Rasgo::Telequinesia: return s - 0.15f;
    case Rasgo::Crece: return s - 0.25f + u.v * float(jugador.nivel - 1);
    case Rasgo::Impulso: return s + u.v * rw.impulso / 5.0f;
    default: return s;
  }
}

void Juego::IniciarRework_() {
  rw.esq_cargas = Luchador().rasgo == Rasgo::Doble ? int(Luchador().v) : 1;
  rw.jefe_idx = Mapa().jefe_medio;
  if (Mapa().regla == Regla::Ring) rw.ring = rw.ring_meta = Mapa().a;
  float rmax = 0.5f;   // el guion saca enemigos que no son de la oleada del mapa
  for (const DefEnemigo& e : datos->enemigos) rmax = std::fmax(rmax, e.radio);
  horda_.celda = 2 * rmax;
}

// ---------------------------------------------------------------- movimiento y reglas de mapa
void Juego::MoverJugador_(float dx, float dy, float v) {
  const DefRework& R = datos->rework;
  const DefMapa& m = Mapa();
  const DefLuchador& u = Luchador();
  Jugador& j = jugador;
  if (rw.pide_esq > 0 && rw.esq_cargas > 0 && rw.esq_t <= 0) {
    if (rw.esq_cd <= 0) rw.esq_cd = R.esq_cada * (u.rasgo == Rasgo::Corte ? 1.3f : 1.0f);
    rw.pide_esq = 0, --rw.esq_cargas, ++rw.esquives, rw.esq_t = R.esq_inv, rw.justo = false;
    rw.esq_x = j.x, rw.esq_y = j.y;
    if (m.regla == Regla::Hielo) rw.vx = rw.vy = 0;   // el esquive corta la inercia
    EventoFijo_(TipoEvento::Esquive, 0, j.x, j.y, R.esq_inv);
  }
  const bool embiste = rw.firma_t > 0 && u.firma == Firma::Embestida;
  if (rw.esq_t > R.esq_inv - kDesliza) {
    j.x += j.dx * R.esq_dist / kDesliza * kDt, j.y += j.dy * R.esq_dist / kDesliza * kDt;
  } else if (embiste) {
    j.x += rw.firma_dir_x * 8.0f / u.dura * kDt, j.y += rw.firma_dir_y * 8.0f / u.dura * kDt;
  } else {
    if (u.rasgo == Rasgo::Quieto) v *= 0.9f;
    if (u.rasgo == Rasgo::Impulso) v *= 1 + u.v * rw.impulso / 5.0f;
    if (rw.cansado > 0) v *= 0.5f;
    if (rw.firma_t > 0 && u.firma == Firma::Rayo) v *= 0.45f;   // el rayo pesa
    if (m.regla == Regla::Nave && rw.activo > 0) v *= 0.55f;
    if (m.regla == Regla::Hielo) {
      const float k = std::fmin(1.0f, m.a * kDt);
      rw.vx += (dx * v * m.b - rw.vx) * k, rw.vy += (dy * v * m.b - rw.vy) * k;
      dx = rw.vx, dy = rw.vy, v = 1;
    }
    j.x += dx * v * kDt, j.y += dy * v * kDt;
  }
  if (m.regla == Regla::Viento) j.x += rw.vx * kDt, j.y += rw.vy * kDt;
  if (m.regla == Regla::Nave) j.y = std::clamp(j.y, -(m.a - 0.6f), m.a - 0.6f);
}

void Juego::PasoRegla_() {
  const DefMapa& m = Mapa();
  Jugador& j = jugador;
  rw.t += kDt;
  const bool activo = rw.activo > 0;
  rw.activo = std::fmax(0.0f, rw.activo - kDt);
  auto aviso = [&](float s) { EventoFijo_(TipoEvento::ReglaMapa, int(m.regla), j.x, j.y, s); };
  switch (m.regla) {
    case Regla::Ring: {   // a = medio lado inicial, b = final, c = vida por segundo fuera
      int f = 0;
      for (const float x : kFaseRing) f += Minuto() >= x;
      const float meta = m.a + (m.b - m.a) * float(f) / 3.0f;
      if (meta < rw.ring_meta) rw.ring_meta = meta, aviso(rw.ring - meta);
      rw.ring = std::fmax(rw.ring_meta, rw.ring - 0.6f * kDt);
      rw.fuera = std::fmax(std::abs(j.x - rw.cx), std::abs(j.y - rw.cy)) > rw.ring;
      if (rw.fuera && victoria_ <= 0) j.vida -= m.c * kDt, j.destello = std::fmax(j.destello, 0.35f);
      break;
    }
    case Regla::Viento:   // cada a s, rafaga de b s con fuerza c; a los enemigos los empuja d veces mas
      if (rw.t >= m.a) {
        rw.t = 0, rw.activo = m.b;
        rw.carga = Azar01() * 2 * kPi;   // hacia donde sopla
        aviso(m.b);
      }
      {
        const float k = m.c * std::fmin(1.0f, std::fmin(rw.activo, m.b - rw.activo) * 1.5f);   // entra y sale suave
        rw.vx = rw.activo > 0 ? std::cos(rw.carga) * k : 0, rw.vy = rw.activo > 0 ? std::sin(rw.carga) * k : 0;
      }
      break;
    case Regla::Altares:   // cada a s se enciende otro; c s dentro de su radio b dan +d de dano 20 s
      if (rw.altar < 0 ? rw.t >= (activo ? 1e9f : 3.0f) : rw.t >= m.a) {
        const float g = Azar01() * 2 * kPi;
        for (int k = 0; k < 3; ++k) rw.ax[k] = j.x + std::cos(g + float(k) * 2 * kPi / 3) * 8, rw.ay[k] = j.y + std::sin(g + float(k) * 2 * kPi / 3) * 8;
        rw.altar = int(Azar() % 3u), rw.carga = 0, rw.t = 0;
        aviso(m.a);
      }
      if (rw.altar >= 0) {
        const float vx = j.x - rw.ax[rw.altar], vy = j.y - rw.ay[rw.altar];
        rw.carga = std::clamp(rw.carga + (vx * vx + vy * vy < m.b * m.b ? kDt : -0.5f * kDt) / std::fmax(0.1f, m.c), 0.0f, 1.0f);
        if (rw.carga >= 1) rw.activo = 20, rw.altar = -1, rw.carga = 0, rw.t = 0, aviso(0);
      }
      if (activo && rw.activo <= 0) rw.t = 0;
      break;
    case Regla::Nave:   // medio pasillo a; cada b s avisa c s antes y la gravedad dura d s
      if (rw.t >= m.b && rw.carga <= 0) rw.carga = 1, aviso(m.c);
      if (rw.t >= m.b + m.c) rw.t = 0, rw.carga = 0, rw.activo = m.d, Jugo_(0, 1, 0.6f, j.x, j.y);
      if (JefeVivo_()) jefe.y = std::clamp(jefe.y, -m.a + 1, m.a - 1);
      break;
    case Regla::Hielo:   // el hielo esta siempre: se dice una vez, al empezar
      if (rw.t >= 4 && rw.t - kDt < 4) aviso(0);
      break;
    case Regla::Namek: {   // cada a s revienta el suelo en b sitios (dano d); con el jefe final, c s para que el planeta estalle
      const bool final = rw.jefe_n == 1 && JefeVivo_();
      if (final && rw.cuenta <= 0) rw.cuenta = m.c, aviso(m.c);
      if (final && (rw.cuenta -= kDt) <= 0) {
        rw.cuenta = 0.001f, j.vida = 0, vidas_extra = 0;
        Jugo_(0, 3, 1.0f, j.x, j.y);
        break;
      }
      if (rw.t < m.a) break;
      rw.t = 0;
      const int n = int(m.b) * (final && rw.cuenta < m.c * 0.5f ? 2 : 1);
      aviso(1.2f);
      for (int k = 0; k < n; ++k)
        if (Efecto2D* e = NuevoEfecto()) {
          const float a = Azar01() * 2 * kPi, r = k == 0 ? 0.0f : 1.5f + Azar01() * 8.0f;
          e->forma = Forma::AvisoRayo, e->hostil = true, e->golpea = false, e->def = 255, e->color = kColorSuelo;
          e->x = j.x + std::cos(a) * r, e->y = j.y + std::sin(a) * r, e->radio = 1.7f, e->dano = m.d, e->vida = e->vida0 = 1.2f + 0.12f * float(k);
        }
      break;
    }
    default: break;
  }
}

void Juego::PasoRework_() {   // antes de mover la horda: aqui la rejilla no vale (EnCirculo / EnSegmento, en PasoMomentos_)
  const DefRework& R = datos->rework;
  const DefLuchador& u = Luchador();
  auto baja = [](float& t) { t = std::fmax(0.0f, t - kDt); };
  baja(rw.pide_esq), baja(rw.esq_t), baja(rw.escudo), baja(rw.purga), baja(rw.cansado);
  const int cargas = u.rasgo == Rasgo::Doble ? int(u.v) : 1;
  if (rw.esq_cargas < cargas) {
    if ((rw.esq_cd -= kDt) <= 0) ++rw.esq_cargas, rw.esq_cd = rw.esq_cargas < cargas ? R.esq_cada : 0;
  } else {
    rw.esq_cd = 0;
  }
  if (rw.tras_jefe > 0 && (rw.tras_jefe -= kDt) <= 0) {   // cayo el de mitad: a esperar al final
    jefe = Jefe{}, rw.tras_jefe = 0, rw.jefe_n = 1, rw.jefe_idx = -1;
    std::memset(ultimo_jefe_, 0, sizeof ultimo_jefe_);
  }
  PasoRegla_();
  const DefMapa& m = Mapa();
  const bool grav = m.regla == Regla::Nave && rw.activo > 0, viento = m.regla == Regla::Viento && rw.activo > 0, campeon = u.rasgo == Rasgo::Campeon;
  for (int i = 0; i < horda_.n; ++i) {
    const DefEnemigo& e = datos->enemigos[tipo_[i]];
    if (viento) horda_.x[i] += rw.vx * m.d * kDt, horda_.y[i] += rw.vy * m.d * kDt;
    if (m.regla == Regla::Nave) horda_.y[i] = std::clamp(horda_.y[i], -m.a, m.a);
    if (quieto_[i] > 0) {
      quieto_[i] -= kDt, horda_.vel[i] = quieto_[i] <= 0 && congelado <= 0 ? e.velocidad : 0;
      continue;
    }
    if (congelado > 0 || e.conducta != Conducta::Persigue || (!grav && !campeon && m.regla != Regla::Nave)) continue;
    const float vx = horda_.x[i] - jugador.x, vy = horda_.y[i] - jugador.y;
    horda_.vel[i] = e.velocidad * (grav ? 0.5f : 1.0f) * (campeon && vx * vx + vy * vy < 12.25f ? u.v : 1.0f);
  }
}

// ---------------------------------------------------------------- golpes de zona
void Juego::GolpeZona_(float x, float y, float r, float dano, int def, float empuje) {
  (void)def;   // no suma a la tecnica: tiene su propia cuenta (firma_dano)
  const int antes = derrotados;
  EnCirculo(x, y, r, [&](int i) { rw.firma_dano += std::fmin(vida_[i], dano), Dano(i, dano, -1, empuje, x, y); });
  const float al_jefe = Luchador().rasgo == Rasgo::Sangre ? dano * 0.35f : dano;   // sin coste de ki, el Kikoho fundia a los jefes en 5 s
  if (JefeEn(x, y, r)) rw.firma_dano += std::fmin(std::fmax(0.0f, jefe.vida), al_jefe), DanoJefe(al_jefe, -1);
  RomperEn(x, y, r);
  rw.firma_kills += derrotados - antes;
}

void Juego::Paralizar_(float x, float y, float r, float s) {
  EnCirculo(x, y, r, [&](int i) { quieto_[i] = std::fmax(quieto_[i], s), destello_[i] = 1; });
}

void Juego::PasoRasgo_() {
  const DefLuchador& u = Luchador();
  Jugador& j = jugador;
  rw.rasgo_t = std::fmax(0.0f, rw.rasgo_t - kDt);
  switch (u.rasgo) {
    case Rasgo::Quieto:
      rw.quieto_s = j.moviendo ? 0 : rw.quieto_s + kDt;
      if (rw.quieto_s > 1 && j.vida > 0) j.vida = std::fmin(j.vida_max, j.vida + u.v * 0.01f * j.vida_max * kDt);
      break;
    case Rasgo::Furia:   // al entrar en furia, estallido
      if (j.vida < 0.35f * j.vida_max && j.vida > 0 && rw.rasgo_t <= 0) {
        rw.rasgo_t = 60;
        GolpeZona_(j.x, j.y, 6, u.dano, -1, 2.5f);
        if (Efecto2D* e = NuevoEfecto())
          e->forma = Forma::Explosion, e->golpea = false, e->def = uint8_t(u.fx), e->color = datos->tecnicas[size_t(u.fx)].color, e->x = j.x, e->y = j.y,
          e->radio = 6, e->vida = e->vida0 = 0.5f;
        Jugo_(5, 1, 0.8f, j.x, j.y);
      }
      break;
    case Rasgo::Generador: DarKi(u.v * kDt); break;
    case Rasgo::Telequinesia:
      if (rw.rasgo_t <= 0) {
        rw.rasgo_t = 6;
        for (int k = 0; k < int(u.v); ++k) {
          int mejor = -1;
          float d = 64;
          for (int i = 0; i < horda_.n; ++i) {
            const float vx = horda_.x[i] - j.x, vy = horda_.y[i] - j.y, d2 = vx * vx + vy * vy;
            if (vida_[i] > 0 && quieto_[i] <= 0 && d2 < d) d = d2, mejor = i;
          }
          if (mejor >= 0) quieto_[mejor] = 2, destello_[mejor] = 1;
        }
      }
      break;
    case Rasgo::Corte:   // Trunks: corta lo que atraviesa al desvanecerse
      if (rw.esq_t > datos->rework.esq_inv - kDesliza) GolpeZona_(j.x, j.y, 1.3f, u.v * (1 + Mult(Efecto::Dano)) * 0.25f, -1, 0.3f);
      break;
    case Rasgo::Impulso: rw.impulso = j.moviendo ? std::fmin(5.0f, rw.impulso + kDt) : 0; break;
    default: break;
  }
}

// ---------------------------------------------------------------- tecnica firma
void Juego::LanzarFirma_() {
  const DefLuchador& u = Luchador();
  Jugador& j = jugador;
  rw.pide_firma = std::fmax(0.0f, rw.pide_firma - kDt);
  if (rw.pide_firma <= 0 || !FirmaLista() || rw.esq_t > 0 || cegado > 0) return;
  rw.pide_firma = 0;
  if (forma == 0 && ki >= 1) {
    Transformar_(1);   // barra llena: se transforma y la firma sale gratis
  } else if (u.rasgo == Rasgo::Sangre) {
    const float c = u.v * j.vida_max;
    if (j.vida <= c + 1) return;
    j.vida -= c;
  } else {
    ki -= u.ki;
    if (forma > 0) forma_t = ki * datos->formas.dura;
  }
  ++rw.firmas;
  rw.firma_t = u.dura, rw.firma_tick = 0, rw.firma_kills = 0;
  rw.firma_dir_x = j.dx, rw.firma_dir_y = j.dy, rw.firma_ang = std::atan2(j.dy, j.dx);
  rw.firma_x = j.x, rw.firma_y = j.y;
  EventoFijo_(TipoEvento::Firma, int(u.firma), j.dx, j.dy, u.dura);
  EventoFijo_(TipoEvento::Tecnica, u.fx, j.dx, j.dy);
  const DefTecnica& d = datos->tecnicas[size_t(u.fx)];
  const float dano = u.dano * (1 + Mult(Efecto::Dano)), area = u.area * (1 + Mult(Efecto::Area));
  auto fx = [&](Forma f, float radio, float vida) -> Efecto2D* {
    Efecto2D* e = NuevoEfecto();
    if (!e) return nullptr;
    e->forma = f, e->golpea = false, e->firma = true, e->def = uint8_t(u.fx), e->color = d.color, e->x = j.x, e->y = j.y, e->radio = radio;
    e->vida = e->vida0 = vida;
    return e;
  };
  switch (u.firma) {
    case Firma::Rayo:
      if (Efecto2D* e = fx(Forma::Rayo, kLargoFirma, u.dura))
        e->ang = rw.firma_ang, e->ancho = area, e->x2 = j.x + j.dx * kLargoFirma, e->y2 = j.y + j.dy * kLargoFirma;
      Jugo_(0, 1, 0.5f, j.x, j.y);
      break;
    case Firma::Bomba:   // cae delante cuando acaba 'dura'
      rw.firma_x = j.x + j.dx * 6, rw.firma_y = j.y + j.dy * 6;
      if (Efecto2D* e = fx(Forma::Sombra, area, u.dura)) e->x = rw.firma_x, e->y = rw.firma_y;
      break;
    case Firma::Disco:   // Kienzan de Krilin: sale recto y se dirige con la mirada
      if (Efecto2D* e = fx(Forma::Disco, area, u.dura)) e->ang = 0;
      break;
    case Firma::Barrido:   // el baston de Goku nino: crece y da dos vueltas; el dibujo lo mueve PasoFirma_
      if (Efecto2D* e = fx(Forma::Rayo, area, u.dura)) e->ang = rw.firma_ang, e->x2 = j.x, e->y2 = j.y;
      break;
    case Firma::Destello:
      Paralizar_(j.x, j.y, area, 2.5f);
      GolpeZona_(j.x, j.y, area, dano, u.fx, 0);
      for (int k = 0; k < nEfectos; ++k) if (efectos[k].hostil && efectos[k].forma == Forma::Bola) efectos[k].vida = 0;
      if (Efecto2D* e = fx(Forma::Anillo, area, 0.8f)) e->color = 0xFFB400;   // blanco no se ve en losa clara
      break;
    case Firma::Sacrificio:
      j.vida = std::fmax(1.0f, j.vida - (u.rasgo == Rasgo::Sangre ? 0.0f : 0.15f * j.vida_max));
      GolpeZona_(j.x, j.y, area, dano, u.fx, 2.0f);   // empuja hacia fuera desde el luchador
      // solo el dibujo va por delante: centrado tapaba a Tenshinhan
      if (Efecto2D* e = fx(Forma::Explosion, area * 0.75f, 0.6f)) e->x += j.dx * area * 0.5f, e->y += j.dy * area * 0.5f;
      Jugo_(6, 1, 1.0f, j.x, j.y);
      break;
    case Firma::Fantasmas:
      for (int k = 0; k < 6; ++k) {
        const float a = rw.firma_ang + float(k) * kPi / 3;
        if (Efecto2D* e = fx(Forma::Bola, 0.45f, 5)) {
          e->golpea = true, e->firma = false, e->dano = dano, e->perfora = 2, e->vx = std::cos(a) * 6, e->vy = std::sin(a) * 6;
          e->objetivo = Cercano(j.x + std::cos(a) * 5, j.y + std::sin(a) * 5, 14);
        }
      }
      break;
    case Firma::Escudo:
      rw.escudo = u.dura;
      if (Efecto2D* e = fx(Forma::Aura, area, u.dura)) e->ancho = 1;
      break;
    case Firma::Congela:
      Paralizar_(j.x, j.y, area, 3.0f);
      GolpeZona_(j.x, j.y, area, dano, u.fx, 0);
      fx(Forma::Anillo, area, 1.0f);
      break;
    default: break;
  }
}

void Juego::PasoFirma_() {
  LanzarFirma_();
  if (rw.firma_t <= 0) return;
  const DefLuchador& u = Luchador();
  Jugador& j = jugador;
  const float dano = u.dano * (1 + Mult(Efecto::Dano)), area = u.area * (1 + Mult(Efecto::Area));
  Efecto2D* e = nullptr;   // su dibujo sigue al luchador
  for (int k = 0; k < nEfectos && !e; ++k) if (efectos[k].firma) e = &efectos[k];
  rw.firma_t -= kDt;
  const bool tick = (rw.firma_tick -= kDt) <= 0;
  if (tick) rw.firma_tick += kTickFirma;
  const float parte = kTickFirma / u.dura;
  auto giro = [&] {   // lo que falta para apuntar a donde mira
    float g = std::atan2(j.dy, j.dx) - rw.firma_ang;
    while (g > kPi) g -= 2 * kPi;
    while (g < -kPi) g += 2 * kPi;
    return g;
  };
  switch (u.firma) {
    case Firma::Disco:
      rw.firma_ang += std::clamp(giro(), -3.5f * kDt, 3.5f * kDt);
      rw.firma_x += std::cos(rw.firma_ang) * 14 * kDt, rw.firma_y += std::sin(rw.firma_ang) * 14 * kDt;
      if (e) e->x = rw.firma_x, e->y = rw.firma_y, e->ang += 12 * kDt;
      if (tick) GolpeZona_(rw.firma_x, rw.firma_y, area, dano, u.fx, 0.3f);   // tres cortes a cada uno que atraviesa
      break;
    case Firma::Barrido: {   // da a cada uno justo cuando el baston pasa por el: un golpe por vuelta, y lo manda lejos
      const float paso = 2 * kPi * kVueltasBarrido * kDt / u.dura, largo = area * std::clamp(std::fmin(u.dura - rw.firma_t, rw.firma_t) / 0.15f, 0.1f, 1.0f);
      const auto barre = [&](float x, float y) {
        float g = std::atan2(y - j.y, x - j.x) - rw.firma_ang;
        while (g < 0) g += 2 * kPi;
        return std::fmod(g, 2 * kPi) < paso;
      };
      const int antes = derrotados;
      EnCirculo(j.x, j.y, largo, [&](int i) {
        if (barre(horda_.x[i], horda_.y[i])) rw.firma_dano += std::fmin(vida_[i], dano), Dano(i, dano, -1, 2.0f, j.x, j.y);
      });
      if (JefeEn(j.x, j.y, largo) && barre(jefe.x, jefe.y)) rw.firma_dano += dano, DanoJefe(dano, -1);
      rw.firma_kills += derrotados - antes;
      rw.firma_ang += paso;
      const float c = std::cos(rw.firma_ang), s = std::sin(rw.firma_ang);
      if (tick) for (float q = 1; q < largo; q += 1.5f) RomperEn(j.x + c * q, j.y + s * q, 0.8f);
      if (e) e->ang = rw.firma_ang, e->x = j.x, e->y = j.y, e->x2 = j.x + c * largo, e->y2 = j.y + s * largo;
      break;
    }
    case Firma::Rayo: {   // el haz gira despacio hacia donde mira y empuja lo que toca
      const float g = giro();
      rw.firma_ang += std::clamp(g, -2.2f * kDt, 2.2f * kDt);
      const float c = std::cos(rw.firma_ang), s = std::sin(rw.firma_ang), x2 = j.x + c * kLargoFirma, y2 = j.y + s * kLargoFirma;
      if (e && e->forma == Forma::Rayo) e->ang = rw.firma_ang, e->x = j.x, e->y = j.y, e->x2 = x2, e->y2 = y2;
      if (!tick) break;
      const int antes = derrotados;
      EnSegmento(j.x, j.y, x2, y2, area, [&](int i) {
        rw.firma_dano += std::fmin(vida_[i], dano * parte), Dano(i, dano * parte, -1, 0.25f, horda_.x[i] - c, horda_.y[i] - s);
      });
      rw.firma_kills += derrotados - antes;
      if (JefeVivo_() && DistSegmento(jefe.x, jefe.y, j.x, j.y, x2, y2) < area * 0.5f + DJ().radio) rw.firma_dano += dano * parte, DanoJefe(dano * parte, -1);
      for (float q = 1; q < kLargoFirma; q += 1.5f) RomperEn(j.x + c * q, j.y + s * q, area * 0.5f);
      break;
    }
    case Firma::Bomba:
      if (rw.firma_t > 0) break;
      GolpeZona_(rw.firma_x, rw.firma_y, area, dano, u.fx, 1.5f);
      if (Efecto2D* x = NuevoEfecto())
        x->forma = Forma::Explosion, x->golpea = false, x->def = uint8_t(u.fx), x->color = datos->tecnicas[size_t(u.fx)].color, x->x = rw.firma_x,
        x->y = rw.firma_y, x->radio = area, x->vida = x->vida0 = 0.6f;
      Jugo_(5, 1, 0.9f, rw.firma_x, rw.firma_y);
      break;
    case Firma::Embestida:
      rw.escudo = std::fmax(rw.escudo, 0.1f);
      if (tick) {
        GolpeZona_(j.x, j.y, area, dano * parte * 2, u.fx, 0.6f);
        if (Efecto2D* x = NuevoEfecto())   // rastro: un estallido de su tecnica por donde ha pasado; encima de el lo tapaba
          x->forma = Forma::Explosion, x->golpea = false, x->def = uint8_t(u.fx), x->color = datos->tecnicas[size_t(u.fx)].color,
          x->x = j.x - rw.firma_dir_x * area * 0.7f, x->y = j.y - rw.firma_dir_y * area * 0.7f, x->radio = area * 0.6f, x->vida = x->vida0 = 0.45f;
      }
      if (rw.firma_t <= 0 && u.rasgo == Rasgo::Cadena && rw.firma_kills >= 5) DarKi(u.v);
      break;
    case Firma::Escudo:
      if (e) e->x = j.x, e->y = j.y;
      if (tick) GolpeZona_(j.x, j.y, area, dano * parte, u.fx, 0.5f);
      break;
    default: break;
  }
  if (rw.firma_t <= 0) rw.firma_t = 0;
}

// ---------------------------------------------------------------- guion del mapa, objetivos y Esferas
void Juego::EmpezarObjetivo_(Momento t, int idx, int n, int enemigo) {
  const DefMapa& m = Mapa();
  const float s = 1 / escala_;   // en una partida acelerada, el reloj del objetivo tambien corre mas
  const float a = Azar01() * 2 * kPi, r = t == Momento::Esfera ? 18.0f : t == Momento::Caza ? 16.0f : 8.0f;
  float x = jugador.x + std::cos(a) * r, y = jugador.y + std::sin(a) * r;
  if (m.regla == Regla::Ring) {   // siempre dentro del ring que quedara
    const float q = rw.ring_meta - 2.5f;
    x = std::clamp(x, rw.cx - q, rw.cx + q), y = std::clamp(y, rw.cy - q, rw.cy + q);
  }
  if (m.regla == Regla::Nave) y = std::clamp(y, -m.a + 2, m.a - 2), x = jugador.x + (std::cos(a) < 0 ? -r : r);
  rw.obj = true, rw.obj_tipo = t, rw.obj_idx = idx, rw.obj_x = x, rw.obj_y = y, rw.obj_prog = 0;
  rw.obj_meta = t == Momento::Zona ? float(n) * s : 1, rw.obj_t = (t == Momento::Esfera ? 25.0f : 50.0f) * s;
  if (t == Momento::Caza) {
    const float pos[2] = {x, y};
    const int i = Aparecer(0, pos, true, enemigo);
    if (i < 0) rw.obj = false;
    else mini_[i] = 2;
  }
}

void Juego::CerrarObjetivo_(bool bien) {
  if (!rw.obj) return;
  rw.obj = false;
  EventoFijo_(TipoEvento::Objetivo, bien, rw.obj_x, rw.obj_y);
  if (!bien) {
    ++rw.objetivos_mal;
    for (int i = 0; i < horda_.n; ++i) if (mini_[i] == 2) mini_[i] = 1;
    if (rw.obj_idx >= 0 && rw.nRepite < kEsferas) rw.repite_idx[rw.nRepite] = rw.obj_idx, rw.repite[rw.nRepite++] = tiempo + 45 / escala_;
    return;
  }
  ++rw.objetivos_ok, ++rw.esferas;
  EventoFijo_(TipoEvento::EsferaTuya, rw.esferas, rw.obj_x, rw.obj_y);
  Jugo_(3, 0, 0, jugador.x, jugador.y);
  if (rw.esferas == kEsferas) rw.pide_deseo = true;
}

void Juego::PasoObjetivo_() {
  if (!rw.obj) return;
  const float vx = jugador.x - rw.obj_x, vy = jugador.y - rw.obj_y, d2 = vx * vx + vy * vy;
  if (rw.obj_tipo == Momento::Zona) {
    if (d2 < 9.0f && (rw.obj_prog += kDt) >= rw.obj_meta) return CerrarObjetivo_(true);
  } else if (rw.obj_tipo == Momento::Esfera) {
    if (d2 < 1.44f) return CerrarObjetivo_(true);
  } else {   // la presa: la flecha la sigue
    for (int i = 0; i < horda_.n; ++i) if (mini_[i] == 2) rw.obj_x = horda_.x[i], rw.obj_y = horda_.y[i];
  }
  if ((rw.obj_t -= kDt) <= 0) CerrarObjetivo_(false);
}

void Juego::PasoMomentos_() {   // despues de mover la horda: la rejilla vale
  const std::vector<DefMomento>& v = Mapa().momentos;
  const float aviso = datos->ritmo.aviso;
  for (size_t k = 0; k < v.size() && victoria_ <= 0; ++k) {
    if (rw.hecho[k]) continue;
    const DefMomento& m = v[k];
    const float t = m.minuto / 15.0f * duracion;
    const bool obj = m.tipo >= Momento::Zona;
    if (tiempo < t - aviso) break;
    if (obj && (rw.obj || rw.esferas >= kEsferas)) continue;   // de uno en uno
    if (!rw.avisado[k]) {
      rw.avisado[k] = true;
      EventoFijo_(TipoEvento::AvisoMomento, int(k), jugador.x, jugador.y, t - tiempo);
    }
    if (tiempo < t) continue;
    rw.hecho[k] = true;
    EventoFijo_(TipoEvento::MomentoYa, int(k), jugador.x, jugador.y);
    if (obj) {
      EmpezarObjetivo_(m.tipo, int(k), m.n, m.enemigo);
    } else if (m.tipo == Momento::Muro) {   // una fila cerrada con un solo hueco
      const float a = Azar01() * 2 * kPi, c = std::cos(a), s = std::sin(a), hueco = (Azar01() - 0.5f) * float(m.n) * 0.6f;
      for (int b = 0; b < m.n; ++b) {
        const float q = float(b) - float(m.n - 1) * 0.5f;
        if (std::abs(q - hueco) < 1.8f) continue;
        const float pos[2] = {jugador.x + c * 15 - s * q * 1.05f, jugador.y + s * 15 + c * q * 1.05f};
        if (Aparecer(HuecoOleada_(), pos) < 0) break;
      }
    } else if (m.tipo == Momento::Elite && m.enemigo >= 0) {
      const float a = Azar01() * 2 * kPi, pos[2] = {jugador.x + std::cos(a) * 18, jugador.y + std::sin(a) * 18};
      if (Aparecer(0, pos, true, m.enemigo) >= 0) ++minijefes_vistos;
    } else {
      Lanzar_(int(m.tipo), m.n, int(k));
    }
  }
  if (rw.nRepite > 0 && !rw.obj && tiempo >= rw.repite[0] && rw.esferas < kEsferas && victoria_ <= 0) {   // la Esfera perdida vuelve una vez
    --rw.nRepite;
    for (int k = 0; k < rw.nRepite; ++k) rw.repite[k] = rw.repite[k + 1], rw.repite_idx[k] = rw.repite_idx[k + 1];
    EventoFijo_(TipoEvento::MomentoYa, -1, jugador.x, jugador.y);
    EmpezarObjetivo_(Momento::Esfera, -1, 1, -1);
  }
  PasoObjetivo_();
  PasoRasgo_();
  PasoFirma_();
}

void Juego::MuerteRework_(int i) {
  const bool elite = mini_[i] || datos->enemigos[tipo_[i]].anillo > 0;
  if (elite) rw.venganza = std::min(rw.venganza + 1, 12);
  if (mini_[i] == 2) rw.obj_x = horda_.x[i], rw.obj_y = horda_.y[i], CerrarObjetivo_(true);
}

bool Juego::JefeCaido_() {
  if (rw.jefe_n > 0) return true;
  rw.tras_jefe = 5, furia = false;
  return false;
}

// ---------------------------------------------------------------- pactos y deseo de Shenron
void Juego::AbrirEleccion_(int cual) {
  const int total = cual == 1 ? int(datos->rework.pactos.size()) : int(datos->rework.deseos.size()), n = std::min(total, cual == 1 ? 2 : 3);
  nOpciones = 0;
  while (nOpciones < n) {
    const int d = int(Azar() % uint32_t(total));
    bool ya = false;
    for (int k = 0; k < nOpciones; ++k) ya = ya || opciones[k].def == d;
    if (!ya) opciones[nOpciones++] = {cual == 1 ? TipoOpcion::Pacto : TipoOpcion::Deseo, d, 1};
  }
  if (cual == 1) opciones[nOpciones++] = {TipoOpcion::Pacto, -1, 1}, ++rw.pactos;
  else rw.pide_deseo = false;
  rw.eligiendo = cual, estado = Estado::Eligiendo;
  EventoFijo_(TipoEvento::PideEleccion, cual, jugador.x, jugador.y);
}

void Juego::AplicarDeseo_(const DefDeseo& d) {
  switch (d.id) {
    case IdDeseo::Poder: rw.perm[int(Efecto::Dano)] += d.v; break;
    case IdDeseo::Inmortal: rw.perm[int(Efecto::Reanimar)] += d.v, ++vidas_extra; break;
    case IdDeseo::Riqueza: zeni += int(d.v * mzeni_); break;
    case IdDeseo::Tecnica: for (int i = 0; i < nTecnicas; ++i) tecnicas[i].nivel = std::min(kNivelMax, tecnicas[i].nivel + int(d.v)); break;
    case IdDeseo::Purga:   // la horda entera desaparece y tarda en volver
      for (int i = 0; i < horda_.n; ++i) if (mini_[i] == 0) Dano(i, 1e9f, -1, 0, jugador.x, jugador.y);
      rw.purga = d.v;
      break;
    case IdDeseo::Rival:   // el jefe final llega herido (o queda herido si ya esta)
      rw.rival = d.v;
      if (rw.jefe_n == 1 && JefeVivo_()) jefe.vida *= d.v;
      break;
  }
}

Entrada Juego::BotRework(Entrada e) const {
  if (!config.rework) return e;
  const Jugador& j = jugador;
  auto hacia = [&](float x, float y, float peso, float cerca) {
    const float vx = x - j.x, vy = y - j.y, d = std::sqrt(vx * vx + vy * vy);
    if (d > cerca) e.x += peso * vx / d, e.y += peso * vy / d;
  };
  if (rw.obj) hacia(rw.obj_x, rw.obj_y, 1.0f, rw.obj_tipo == Momento::Zona ? 1.5f : rw.obj_tipo == Momento::Caza ? 4.0f : 0.0f);
  if (rw.altar >= 0) hacia(rw.ax[rw.altar], rw.ay[rw.altar], 0.8f, 0.8f);
  const float borde = std::fmax(std::abs(j.x - rw.cx), std::abs(j.y - rw.cy));
  if (Mapa().regla == Regla::Ring && borde > rw.ring_meta - 1.5f) hacia(rw.cx, rw.cy, 4.0f, 0);
  int cerca = 0;
  bool peligro = false;
  for (int i = 0; i < horda_.n; ++i) {
    const float vx = horda_.x[i] - j.x, vy = horda_.y[i] - j.y, d2 = vx * vx + vy * vy;
    cerca += d2 < 36, peligro = peligro || (d2 < 1.0f && quieto_[i] <= 0);
  }
  for (int k = 0; k < nEfectos && !peligro; ++k) {
    const Efecto2D& f = efectos[k];
    const float vx = f.x - j.x, vy = f.y - j.y, d2 = vx * vx + vy * vy;
    peligro = f.hostil && ((f.forma == Forma::Bola && d2 < 1.5f) || (f.forma == Forma::AvisoRayo && f.vida < 0.2f && d2 < f.radio * f.radio));
  }
  e.esquive = peligro && rw.esq_cargas > 0 && rw.esq_t <= 0;
  const bool jefe_cerca = JefeVivo_() && (jefe.x - j.x) * (jefe.x - j.x) + (jefe.y - j.y) * (jefe.y - j.y) < 100;
  e.firma = FirmaLista() && (cerca >= 12 || jefe_cerca) && (Luchador().rasgo != Rasgo::Sangre || j.vida > 0.5f * j.vida_max);
  return e;
}
