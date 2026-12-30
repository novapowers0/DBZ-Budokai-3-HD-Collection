// SPDX-License-Identifier: MIT
#include "sim.h"
#include "reglas_equipo.h"
#include "vuelo_b3.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

namespace dbz3::another_road {
namespace {
using Orden = render::OrdenAliadoVista;
using Fx = render::TipoFxVista;
constexpr float kDt = 1.0f / 60;
constexpr float kContacto = 40;
constexpr float kBola = 300;

auto PorPlaza(auto& lista, int plaza) -> decltype(&lista.front()) {
  for (auto& u : lista)
    if (u.plaza == plaza) return &u;
  return nullptr;
}

int Porcentaje(const auto& u) {
  return u.hp_max > 0 ? int(100 * u.hp / u.hp_max) : 0;
}

// Copia compacta del perfil en cada unidad para que la IA no dependa de tablas globales.
int Empaquetar(const DefPerfilIA& p) {
  auto peso = [](int v) { return std::clamp(v, 0, 127); };
  return peso(p.peso_ciudad) | (peso(p.peso_caza) << 7) | (peso(p.peso_cura) << 14) |
         (peso(p.umbral_retirada_pct) << 21) | (int(p.prioriza_ciudad) << 28) | (int(p.busca_bolas) << 29);
}

DefPerfilIA Perfil(int bits) {
  return {0,
          bits & 127,
          (bits >> 7) & 127,
          (bits >> 14) & 127,
          (bits >> 21) & 127,
          bool(bits & (1 << 28)),
          bool(bits & (1 << 29))};
}

// B3 HD, sub_821C4DA0 (EU 821C3B88). Ejes de ocho bits con signo.
constexpr float radian = 2 * std::numbers::pi_v<float> / 65536.f;
float EjeVuelo(float eje) {
  int valor = std::clamp(int(std::round(eje * 128.f)), -128, 127);
  return (valor - std::clamp(valor, -32, 32)) / 96.f;
}

void ConsumirKi(auto& u, bool mueve, bool dash) {
  u.volando_rapido = mueve && dash && u.bloqueo_ki <= 0 && u.ki > 0;
  if (u.volando_rapido) {
    u.ki = std::max(0.f, u.ki - 10);
    if (!u.ki) u.bloqueo_ki = 3000;
  } else {
    int r = mueve ? u.recarga_vuelo : u.recarga_reposo;
    u.ki = std::min(3000.f, u.ki + r);
    u.bloqueo_ki = std::max(0.f, u.bloqueo_ki - r);
  }
}

void Volar(auto& u, float dx, float dz, bool dash, float sx, float sz) {
  float longitud = std::hypot(dx, dz);
  bool mueve = longitud > 0.001f;
  ConsumirKi(u, mueve, dash);
  float v = mueve ? (u.volando_rapido ? u.velocidad_dash : u.velocidad_base) / longitud : 0;
  u.vx = dx * v / sx;
  u.vz = dz * v / sz;
  u.x += u.vx;
  u.z += u.vz;
}

void Separar(auto& u, int espera) {
  u.combate_con_plaza = -1;
  u.espera_combate = espera;
  u.estado_ia = u.ia_timer = u.paso_ataque_ciudad = 0;
  u.tiene_obj = u.volando_rapido = false;
  u.objetivo_plaza = u.objetivo_ciudad = -1;
  u.obj_x = u.obj_z = 0;
  u.vx = u.vz = 0;
}

void ResolverCaida(auto& pierde, auto& gana, auto& bolas, int& bajas, int& derrotados) {
  for (auto& b : bolas)
    if (b.portador_plaza == pierde.plaza) {
      b.portador_plaza = gana.plaza;
      b.x = gana.x;
      b.z = gana.z;
      b.recogida = gana.bando < 2;
    }
  Separar(pierde, 60);
  Separar(gana, 60);
  if (pierde.reserves > 0) {
    --pierde.reserves;
    pierde.hp = std::max(1, int(pierde.hp_max) / 2);
    pierde.en_retirada = true;
  } else {
    pierde.hp = 0;
    pierde.activa = false;
    pierde.derrotada = true;
    ++(pierde.bando >= 2 ? derrotados : bajas);
  }
}

int MetaBolas(const DefMision& m) {
  return m.objetivo_clave == "bolas3"   ? 3
         : m.objetivo_clave == "bolas5" ? 5
         : m.objetivo_clave == "bolas7" ? 7
                                        : 0;
}

// Tras los disparadores de oleada se guardan dos eventos históricos y los retos cronometrados.
size_t DanoRecibido(const DefMision& m) {
  return m.oleadas.size();
}
size_t BolaEnemiga(const DefMision& m) {
  return m.oleadas.size() + 1;
}
size_t Reto(const DefMision& m, size_t i) {
  return m.oleadas.size() + 2 + i;
}

bool RivalReto(int id, const std::string& clave) {
  switch (id) {
    case 8:
      return clave == "pic";
    case 9:
      return clave == "vgt";
    case 11:
      return clave == "kll" || clave == "18g";
    case 12:
      return clave == "dbr";
    case 38:
      return clave == "bul";
    default:
      return true;
  }
}
}  // namespace

uint32_t SimMapa::SiguienteRng() {
  return AleatorioAR(rng_);
}

float SimMapa::EscalaX() const {
  return bioma_ ? (bioma_->max_x - bioma_->min_x) / 2000 : 1;
}
float SimMapa::EscalaZ() const {
  return bioma_ ? (bioma_->max_z - bioma_->min_z) / 2000 : 1;
}
float SimMapa::DistMundo(float x, float z, float xx, float zz) const {
  return std::hypot((xx - x) * EscalaX(), (zz - z) * EscalaZ());
}

void SimMapa::LimitarPosicion(float* x, float* z) const {
  float bx = 1000 - 88 / EscalaX(), bz = 1000 - 88 / EscalaZ();
  *x = std::clamp(*x, -bx, bx);
  *z = std::clamp(*z, -bz, bz);
}

void SimMapa::EmitirFx(Fx tipo, float x, float z, int dur) {
  fx_.push_back({tipo, x, z, 0, dur});
}

void SimMapa::PonerAviso(const std::string& hablante, const std::string& es, const std::string& en,
                         int ticks) {
  aviso_hablante_ = hablante;
  aviso_comlink_es_ = es;
  aviso_comlink_en_ = en;
  aviso_ticks_ = ticks;
}

static const DefCarta* CartaDeNivel(const CatalogoAR& cat, int nivel, uint64_t& rng) {
  nivel = std::min(nivel, 10);
  if (std::none_of(cat.cartas.begin(), cat.cartas.end(), [nivel](const auto& c) { return c.nivel == nivel; }))
    return cat.cartas.empty() ? nullptr : &cat.cartas.front();  // SB2 08907054: sin carta de ese nivel, C000
  for (;;) {
    const auto& c = cat.cartas[AleatorioAR(rng) % cat.cartas.size()];
    if (c.nivel == nivel) return &c;
  }
}

const DefCarta* SimMapa::CartaAleatoriaDeNivel(const CatalogoAR& cat, int nivel) {
  return CartaDeNivel(cat, nivel, rng_);
}

const std::vector<std::string>& SimMapa::Premios(int plaza) const {
  static const std::vector<std::string> vacio;
  const auto* u = duelo_directo_ ? nullptr : PorPlaza(unidades_, plaza);
  return u ? u->premios : vacio;
}

void SimMapa::QuitarPremio(int plaza, const std::string& id) {
  if (auto* u = PorPlaza(unidades_, plaza))
    if (auto it = std::find(u->premios.begin(), u->premios.end(), id); it != u->premios.end()) u->premios.erase(it);
}

// SB2 08811d6c: quien cae con semilla sale despedido en la dirección vencedor -> vencido.
// ponytail: velocidad (la de acometida) y 120 ticks estimados; medir en el original si se nota la diferencia.
void SimMapa::Despedir(EstadoUnidad& cae, const EstadoUnidad& gana) {
  float dx = (cae.x - gana.x) * EscalaX(), dz = (cae.z - gana.z) * EscalaZ();
  const float n = std::hypot(dx, dz);
  if (n < 1e-3f) dx = 1, dz = 0;
  else dx /= n, dz /= n;
  cae.despido = render::kDespidoTicks;
  cae.despido_x = dx * cae.velocidad_dash * render::kDespidoTicks / EscalaX();
  cae.despido_z = dz * cae.velocidad_dash * render::kDespidoTicks / EscalaZ();
  cae.espera_combate = render::kDespidoTicks + 60;
  cae.en_retirada = true;
  EmitirFx(Fx::Impacto, cae.x, cae.z, 42);
  if (&gana != &unidades_[piloto_idx_]) return;
  // El vencedor mira al rival y la cámara se ladea 27 grados para que no lo tape al alejarse.
  rumbo_ = int(std::atan2(-dx, -dz) / radian) & 65535;
  desfase_camara_ = 5000;
  cam_yaw_ = int16_t(rumbo_ - desfase_camara_) * radian;
}

bool SimMapa::EscenaDeCierre() const {
  return aviso_ticks_ > 0 || !refuerzos_.empty() ||
         std::any_of(unidades_.begin(), unidades_.end(), [](auto& u) { return u.despido > 0; });
}

int SimMapa::Refuerzo() const {
  // Antes se ve entero el despido del que acaba de caer.
  const bool despido = std::any_of(unidades_.begin(), unidades_.end(), [](auto& u) { return u.despido > 0; });
  return refuerzos_.empty() || despido ? -1 : refuerzos_.front();
}

int SimMapa::AliadoParaSenzu() const {
  const auto& p = unidades_[piloto_idx_];
  if (p.reserves <= 0) return -1;
  for (size_t i = 0; i < unidades_.size(); ++i) {
    const auto& a = unidades_[i];
    if (a.activa && a.bando == 1 && a.reserves < 5 && DistMundo(a.x, a.z, p.x, p.z) <= kContacto) return int(i);
  }
  return -1;
}

bool SimMapa::Iniciar(const CatalogoAR& cat, const CampanaAR& campana, int id,
                      const std::vector<std::string>& equipo, uint64_t semilla) {
  *this = SimMapa{};
  auto* m = cat.BuscarMision(id);
  if (!m || m->aliados.empty() || m->enemigos.empty() || m->plazas_equipo < 1) return false;
  bioma_ = cat.BuscarBioma(m->bioma);
  if (!bioma_ || EscalaX() <= .088f || EscalaZ() <= .088f) return false;
  rng_ = semilla;
  // Sorteo de los premios aparte: no altera el de la IA y depende de la campaña, no del intento.
  uint64_t rng_premios = campana.SemillaCartas() ^ (uint64_t(id) << 32);
  dificultad_ = campana.Dificultad();
  auto solicitado = campana.Equipo();
  std::copy_n(equipo.begin(), std::min(equipo.size(), solicitado.size()), solicitado.begin());
  const auto plantilla = ResolverEquipo(cat, campana, *m, solicitado);
  duelo_directo_ = m->duelo_directo;
  medidor_buu_ = m->medidor_buu > 0 ? 0.f : -1.f;
  if (!duelo_directo_) {
    for (const auto& c : m->ciudades) {
      ciudades_.push_back(
          {c.plaza, c.id_ciudad, c.nombre_es, c.nombre_en, c.x, c.z, c.hp, c.hp_max, c.radio});
      ciudades_.back().destruida = c.hp <= 0;
    }
    if (m->modo_fld == 1 || MetaBolas(*m))
      for (const auto& b : m->bolas)
        bolas_.push_back({b.estrella, b.portador_plaza, b.x, b.z, b.portador_plaza >= 0,
                          b.portador_plaza >= 0 && b.portador_plaza < 3});
  }
  auto agregar = [&](const DefUnidadMision& def, bool aliado) {
    size_t i = unidades_.size();
    const bool elegir = aliado && !equipo.empty() && def.plaza >= 0 && def.plaza < CupoEquipo(*m);
    const auto& clave = elegir ? plantilla[def.plaza] : def.clave;
    const int deseada = elegir ? FormaPermitida(cat, campana, *m, def.plaza, clave, campana.FormaElegida(clave))
                               : def.forma;
    auto* p = cat.BuscarPersonaje(clave);
    if (!p || p->formas.empty() || PorPlaza(unidades_, def.plaza)) return false;
    const DefForma* forma = nullptr;
    for (const auto& f : p->formas) {
      if (!f.con_hp_base || f.hp_base <= 0) continue;
      if (!forma || f.forma == deseada) forma = &f;
      if (f.forma == deseada) break;
    }
    if (!forma) return false;
    auto& u = unidades_.emplace_back();
    u.clave = clave;
    u.nombre_es = p->nombre_es;
    u.nombre_en = p->nombre_en;
    u.plaza = def.plaza;
    u.principal = def.principal;
    u.bando = aliado ? (i == 0 ? 0 : 1) : (def.principal ? 3 : 2);
    // Únicamente al desplegar el equipo. La rueda puede sustituir la orden desde el primer paso.
    if (u.bando == 1 && elegir && !duelo_directo_) u.orden = campana.OrdenInicial(clave);
    u.activa = aliado || duelo_directo_ || def.grupo != "reserva";
    u.forma = forma->forma;
    u.x = def.x;
    u.z = def.z;
    LimitarPosicion(&u.x, &u.z);
    u.velocidad_base = forma->vuelo;
    u.velocidad_dash = forma->dash;
    u.recarga_vuelo = forma->recarga_vuelo;
    u.recarga_reposo = forma->recarga_reposo;
    u.hp_max = aliado ? campana.HpMaxPersonaje(cat, clave, u.forma) : def.hp_max;
    u.hp = aliado ? u.hp_max : std::min(def.hp, u.hp_max);
    if (aliado) {
      u.stats = campana.StatsPersonaje(cat, clave);
    } else if (def.nivel_carta_aleatoria >= 0) {
      if (const auto* c = CartaAleatoriaDeNivel(cat, def.nivel_carta_aleatoria)) {
        CampanaAR rival;
        TableroPersonaje equipo_rival;
        equipo_rival.ranuras_abiertas = 0x1ff;
        equipo_rival.casillas[SiguienteRng() % 9] = c->id;
        rival.SetTableros({{clave, equipo_rival}});
        u.stats = rival.StatsPersonaje(cat, clave);
        u.hp_max = std::min(7000.f, u.hp_max + 45 * u.stats[0]);
        u.hp = std::min(u.hp_max, u.hp + 45 * u.stats[0]);
      }
    }
    u.ataque_auto = aliado ? forma->ataque_auto : def.ataque_auto;
    u.defensa_auto = aliado ? forma->defensa_auto : def.defensa_auto;
    u.potencia_ciudad = def.potencia_ciudad;
    // 08829764: el duelo directo entra sin mapa. Las semillas del FLD
    // no deben convertir un único resultado en varios combates consecutivos.
    u.reserves = duelo_directo_ ? 0 : def.reservas;
    if (!duelo_directo_)
      for (int nivel : def.cartas_premio)
        if (const auto* c = CartaDeNivel(cat, nivel, rng_premios)) u.premios.push_back(c->id);
    for (size_t k = u.premios.size(); k > 1; --k)
      std::swap(u.premios[k - 1], u.premios[AleatorioAR(rng_premios) % k]);
    auto* perfil = cat.BuscarPerfilIA(aliado ? p->ia_defecto : def.ia);
    u.ia_id = Empaquetar(perfil ? *perfil : DefPerfilIA{});
    u.color = aliado ? (i ? 0xff70de81u : 0xff43caffu) : (def.principal ? 0xffbc53ddu : 0xff4849ffu);
    return true;
  };
  for (const auto& a : m->aliados) {
    if (!agregar(a, true)) return false;
    if (duelo_directo_ || int(unidades_.size()) >= m->plazas_equipo) break;
  }
  for (const auto& e : m->enemigos) {
    if (!agregar(e, false)) return false;
    if (duelo_directo_) break;
  }
  mision_ = m;
  oleadas_disparadas_.resize(Reto(*m, m->retos.size()));
  ComprobarOleadas();
  refuerzos_.clear();  // los del principio ya se ven en el barrido de entrada
  if (duelo_directo_) ComprobarIntercepcionJugador();
  return true;
}

std::string SimMapa::ClavePiloto() const {
  return mision_ ? unidades_[piloto_idx_].clave : "";
}
int SimMapa::FormaDeUnidad(const std::string& clave, bool solo_aliados) const {
  int forma = -1;
  for (const auto& u : unidades_) {
    if (u.clave != clave || (solo_aliados && u.bando >= 2)) continue;
    if (forma >= 0 && forma != u.forma) return -2;
    forma = u.forma;
  }
  return forma;
}

int SimMapa::FormaPiloto() const {
  return mision_ ? unidades_[piloto_idx_].forma : 0;
}
int SimMapa::KiActual() const {
  return mision_ ? int(unidades_[piloto_idx_].ki) : 0;
}
float SimMapa::BloqueoKi() const {
  return mision_ ? unidades_[piloto_idx_].bloqueo_ki : 0;
}
int SimMapa::SenzuAliados() const {
  int n = 0;
  for (const auto& u : unidades_)
    if (u.activa && u.bando < 2) n += u.reserves;
  return n;
}
int SimMapa::SenzuEnemigos() const {
  int n = 0;
  for (const auto& u : unidades_)
    if (u.activa && u.bando >= 2) n += u.reserves;
  return n;
}

void SimMapa::ActualizarImpactos() {
  std::erase_if(impactos_, [&](auto& golpe) {
    if (--golpe.ticks_restantes > 0) return false;
    auto& c = ciudades_[golpe.ciudad_idx];
    c.hp = std::max(0.f, c.hp - golpe.dano);
    if (c.hp == 0 && !c.aviso_cero) {
      c.destruida = c.aviso_cero = c.aviso_bajo30 = true;
      PonerAviso("nar", c.nombre_es + " ha caído", c.nombre_en + " has fallen");
      EmitirFx(Fx::Alerta, c.x, c.z);
    }
    EmitirFx(Fx::Impacto, c.x, c.z);
    return true;
  });
}

void SimMapa::ActualizarCiudades() {
  for (auto& u : unidades_) u.curando = false;
  for (auto& c : ciudades_) {
    auto cerca = [&](const auto& u) {
      return u.activa && u.estado_ia < 6 && !u.en_retirada && DistMundo(u.x, u.z, c.x, c.z) <= c.radio;
    };
    bool aliado = false, enemigo = false;
    for (const auto& u : unidades_)
      if (cerca(u)) (u.bando < 2 ? aliado : enemigo) = true;
    c.curando = aliado && !enemigo && c.hp < c.hp_max;
    c.bajo_ataque = enemigo && !aliado;  // SB2: con un aliado dentro no hay alarma
    if (aliado != enemigo) {
      double f = double(c.hp) / c.hp_max;
      int cura = aliado ? int(90 * (.1 + .9 * f)) : int(50 * (1 - .9 * f) + 1e-9);
      for (auto& u : unidades_)
        if (cerca(u)) {
          u.hp = std::min(u.hp_max, u.hp + cura);
          u.curando = true;  // como en el original, también con la salud y la ciudad completas
        }
      if (c.curando) c.hp = std::min(c.hp_max, c.hp + 40);
    }
    c.destruida = c.hp <= 0;
    if (c.destruida && !c.aviso_cero) {
      c.aviso_cero = c.aviso_bajo30 = true;
      PonerAviso("nar", c.nombre_es + " ha caído", c.nombre_en + " has fallen");
      EmitirFx(Fx::Alerta, c.x, c.z);
    } else if (Porcentaje(c) <= 30 && !c.aviso_bajo30) {
      c.aviso_bajo30 = true;
      PonerAviso("nar", c.nombre_es + " en peligro", c.nombre_en + " in danger");
      EmitirFx(Fx::Alerta, c.x, c.z);
    } else if (Porcentaje(c) > 30 && c.aviso_bajo30) {
      c.aviso_bajo30 = false;
      PonerAviso("nar", c.nombre_es + " recuperada", c.nombre_en + " recovered");
    }
    if (!c.destruida) c.aviso_cero = false;
  }
}

void SimMapa::ActualizarIAUnidades(const EntradaMapa& in) {
  const auto& piloto = unidades_[piloto_idx_];
  for (auto& u : unidades_) {
    if (!u.activa || u.bando == 0) continue;
    bool aliado = u.bando == 1;
    if (aliado && in.aplicar_orden && (in.aliado_orden == -1 || in.aliado_orden == u.plaza)) {
      u.orden = in.orden;
      if (u.combate_con_plaza < 0) u.ia_timer = 0;
    }
    if (u.combate_con_plaza >= 0 || u.en_retirada) continue;
    auto distancia = [&](const auto& v) { return DistMundo(u.x, u.z, v.x, v.z); };
    auto destino = [&](const auto& v) {
      u.obj_x = v.x;
      u.obj_z = v.z;
      u.tiene_obj = true;
    };
    auto perfil = Perfil(u.ia_id);
    auto* actual = PorPlaza(unidades_, u.objetivo_plaza);
    if (actual && actual->activa)
      destino(*actual);
    else if (actual)
      u.ia_timer = 0;
    if (--u.ia_timer <= 0) {
      u.ia_timer = 24 + int(SiguienteRng() % 24);
      u.objetivo_plaza = u.objetivo_ciudad = -1;
      u.tiene_obj = false;
      const EstadoUnidad* rival = nullptr;
      float mejor = 1e9f;
      for (const auto& v : unidades_) {
        if (!v.activa || (v.bando < 2) == aliado || v.en_retirada || v.combate_con_plaza >= 0) continue;
        float d = distancia(v);
        if (perfil.busca_bolas)
          for (const auto& b : bolas_)
            if (b.portador_plaza == v.plaza) d *= .1f;
        if (d < mejor) {
          mejor = d;
          rival = &v;
        }
      }
      bool cura = aliado ? u.orden == Orden::Curarse
                         : Porcentaje(u) <= perfil.umbral_retirada_pct && perfil.peso_cura > 0 &&
                               int(SiguienteRng() % 100) < perfil.peso_cura;
      int ciudad = -1;
      mejor = 1e9f;
      for (size_t j = 0; j < ciudades_.size(); ++j) {
        const auto& c = ciudades_[j];
        if (!aliado && c.hp <= 0) continue;
        float d = distancia(c);
        if (aliado && u.orden == Orden::DefenderCiudad)
          d += (c.bajo_ataque ? -20000 : 0) + 60 * Porcentaje(c);
        if (cura && c.bajo_ataque && aliado) d += 10000;
        // ARAI.DAT: solo estos perfiles buscan la ciudad con menos salud (0881C760); los demás, la más cercana.
        if (!aliado && !cura && (u.ia_id == 8 || u.ia_id == 17 || u.ia_id == 19 || u.ia_id == 29)) d += 100000.f * Porcentaje(c);
        if (d < mejor) {
          mejor = d;
          ciudad = int(j);
        }
      }
      auto perseguir = [&](const auto& v) {
        destino(v);
        u.objetivo_plaza = v.plaza;
      };
      auto irCiudad = [&] {
        u.objetivo_ciudad = ciudad;
        destino(ciudades_[ciudad]);
      };
      if (aliado && u.orden == Orden::Seguir) {
        perseguir(piloto);
      } else if (ciudad >= 0 && (cura || (aliado && u.orden == Orden::DefenderCiudad))) {
        irCiudad();
        if (!cura && rival && DistMundo(rival->x, rival->z, u.obj_x, u.obj_z) <= ciudades_[ciudad].radio)
          perseguir(*rival);
      } else if (aliado && u.orden == Orden::Patrullar && !ciudades_.empty()) {
        ciudad = int((ticks_ / 480 + u.plaza) % ciudades_.size());
        irCiudad();
        if (rival && distancia(*rival) < 500) perseguir(*rival);
      } else {
        if (perfil.busca_bolas) {
          mejor = 1e9f;
          for (const auto& b : bolas_)
            if (b.portador_plaza < 0 && distancia(b) < mejor) {
              mejor = distancia(b);
              destino(b);
            }
        }
        if (!u.tiene_obj) {
          int peso = perfil.peso_ciudad * (perfil.prioriza_ciudad ? 2 : 1);
          bool urbano = !aliado && ciudad >= 0 &&
                        (!rival || (distancia(*rival) > 500 &&
                                    int(SiguienteRng() % std::max(1, peso + perfil.peso_caza)) < peso));
          if (urbano)
            irCiudad();
          else if (rival)
            perseguir(*rival);
        }
      }
    }
    float dx = (u.obj_x - u.x) * EscalaX(), dz = (u.obj_z - u.z) * EscalaZ();
    float d = std::hypot(dx, dz);
    bool ataca = !aliado && u.objetivo_ciudad >= 0 && d <= ciudades_[u.objetivo_ciudad].radio &&
                 ciudades_[u.objetivo_ciudad].hp > 0 && u.potencia_ciudad > 0;
    bool persigue = u.objetivo_plaza >= 0 && (!aliado || u.objetivo_plaza != piloto.plaza);
    if (ataca || !u.tiene_obj || d <= (persigue ? kContacto * .75f : 60.f)) dx = dz = 0;
    Volar(u, dx, dz, d > 800 && (aliado || perfil.peso_caza > perfil.peso_ciudad), EscalaX(), EscalaZ());
    LimitarPosicion(&u.x, &u.z);
    u.estado_ia = ataca ? 5 : u.volando_rapido ? 2 : (dx || dz) ? 1 : 0;
    if (!ataca) {
      u.paso_ataque_ciudad = 0;
      continue;
    }
    // SB2 0881E260: al empezar cada ataque, 2 de cada 5 son una ráfaga (0882E4C0) y el resto un golpe (0882E1BC).
    // Duran lo que sus movimientos 0x10 y 0x11: 150 y 40 cuadros. La ráfaga da seis golpes de potencia/5.
    if (!u.paso_ataque_ciudad) u.rafaga_ciudad = SiguienteRng() % 5 < 2;
    const int paso = ++u.paso_ataque_ciudad;
    constexpr int marcas[] = {74, 82, 90, 98, 106, 116};
    const bool golpe = u.rafaga_ciudad ? std::find(std::begin(marcas), std::end(marcas), paso) != std::end(marcas) : paso == 15;
    if (golpe && impactos_.size() < 64) {
      impactos_.push_back({u.objetivo_ciudad, 10 * (u.rafaga_ciudad ? u.potencia_ciudad / 5 : u.potencia_ciudad), int(d / 20)});
      EmitirFx(Fx::Rayo, u.x, u.z);
    }
    if (paso >= (u.rafaga_ciudad ? 150 : 40)) u.paso_ataque_ciudad = 0;
  }
}

void SimMapa::ActualizarAutocombates() {
  paso_autobatalla_ = (paso_autobatalla_ + 1) % 60;
  auto atacar = [&](EstadoUnidad& a, EstadoUnidad& b) {
    const auto ataque = BonosDeFicha(a.ataque_auto, a.defensa_auto, a.stats);
    const auto defensa = BonosDeFicha(b.ataque_auto, b.defensa_auto, b.stats);
    b.hp = std::max(0.f, b.hp - DanoCombate(ataque, defensa, rng_));
    if (b.bando < 2 && RivalReto(mision_->id, a.clave)) oleadas_disparadas_[DanoRecibido(*mision_)] = true;
    if (b.hp > 0) return true;
    if (b.reserves > 0) EmitirFx(Fx::Cura, b.x, b.z, 42);
    ResolverCaida(b, a, bolas_, bajas_aliadas_, enemigos_derrotados_);
    if (b.activa) Despedir(b, a);  // SB2 08811198: también sale despedido quien cae sin jugar el duelo
    return false;
  };
  for (auto& a : unidades_) {
    if (a.bando != 1 || !a.activa || a.espera_combate > 0) continue;
    auto* b = PorPlaza(unidades_, a.combate_con_plaza);
    if (!b) {
      for (auto& e : unidades_) {
        if (e.bando < 2 || !e.activa || e.combate_con_plaza >= 0 || e.espera_combate > 0 ||
            DistMundo(a.x, a.z, e.x, e.z) > kContacto)
          continue;
        b = &e;
        Separar(a, 0);
        Separar(e, 0);
        a.combate_con_plaza = e.plaza;
        e.combate_con_plaza = a.plaza;
        a.estado_ia = e.estado_ia = 8;
        break;
      }
    }
    if (!b) continue;
    if (paso_autobatalla_ % 30 == 0) EmitirFx(Fx::Impacto, a.x, a.z);
    if (++a.ia_timer >= 60) {
      a.ia_timer = 0;
      if (atacar(a, *b)) atacar(*b, a);
    }
  }
}

void SimMapa::ComprobarOleadas() {
  if (duelo_directo_) return;
  bool vacio = std::none_of(unidades_.begin(), unidades_.end(),
                            [](const auto& u) { return u.activa && u.bando >= 2; });
  // Las altas por baja tienen prioridad. Después se evalúa el vaciado una sola vez por lote.
  for (bool porVacio : {false, true}) {
    if (porVacio && !vacio) break;
    for (size_t i = 0; i < mision_->oleadas.size(); ++i) {
      const auto& o = mision_->oleadas[i];
      if (oleadas_disparadas_[i] || (o.disparador == "sin_enemigos") != porVacio) continue;
      auto* fuente = PorPlaza(unidades_, o.plaza_disparadora);
      if (!porVacio && (!fuente || !fuente->derrotada)) continue;
      auto* u = PorPlaza(unidades_, o.plaza);
      if (!u || u->derrotada) continue;
      oleadas_disparadas_[i] = true;
      u->activa = true;
      refuerzos_.push_back(int(u - unidades_.data()));
      vacio = false;
      EmitirFx(Fx::Refuerzo, u->x, u->z, 48);
      PonerAviso(u->clave, "¡Refuerzos enemigos!", "Enemy reinforcements!");
    }
  }
  if (foco_enemigo_idx_ < 0 || !unidades_[foco_enemigo_idx_].activa) {
    foco_enemigo_idx_ = -1;
    for (size_t i = 0; i < unidades_.size(); ++i)
      if (unidades_[i].activa && unidades_[i].bando >= 2) {
        foco_enemigo_idx_ = int(i);
        break;
      }
  }
}

void SimMapa::ComprobarBolas() {
  for (auto& b : bolas_) {
    auto* portador = PorPlaza(unidades_, b.portador_plaza);
    if (!portador || !portador->activa) {
      portador = nullptr;
      for (auto& u : unidades_) {
        if (u.activa && !u.en_retirada && DistMundo(b.x, b.z, u.x, u.z) <= kBola &&
            (!portador || u.plaza < portador->plaza))
          portador = &u;
      }
    }
    b.portador_plaza = portador ? portador->plaza : -1;
    if (!b.recogida && portador && portador->bando < 2) EmitirFx(Fx::Recogida, portador->x, portador->z, 36);
    b.recogida = portador && portador->bando < 2;
    if (portador) {
      b.x = portador->x;
      b.z = portador->z;
      b.descubierta = true;
      if (!b.recogida) oleadas_disparadas_[BolaEnemiga(*mision_)] = true;
    }
  }
}

void SimMapa::ComprobarIntercepcionJugador() {
  auto& p = unidades_[piloto_idx_];
  if (!p.activa || p.espera_combate > 0) return;
  for (auto& e : unidades_) {
    if (!e.activa || e.bando < 2 || e.espera_combate > 0 ||
        (!duelo_directo_ && DistMundo(p.x, p.z, e.x, e.z) > kContacto))
      continue;
    if (auto* a = PorPlaza(unidades_, e.combate_con_plaza)) Separar(*a, 60);
    Separar(e, 0);
    solicitud_ = {true,
                  p.plaza,
                  e.plaza,
                  p.clave,
                  e.clave,
                  p.forma,
                  e.forma,
                  int(p.hp_max),  // SB2 0882705C: lado 0 entra con el HP base completo de la forma
                  int(p.hp_max),
                  int(e.hp),
                  int(e.hp_max),
                  mision_->reloj_pierde ? 0 : std::max(0, mision_->tiempo_s - int(ticks_ / 60)),  // SB2 para el reloj al pelear
                  mision_->escenario_b3,
                  mision_->cielo_oscuro,
                  BonosDeFicha(e.ataque_auto, e.defensa_auto, e.stats),
                  rng_ ^ (uint64_t(ticks_) << 32) ^ uint64_t(e.plaza)};
    return;
  }
}

void SimMapa::AplicarResultadoDuelo(bool victoria, bool empate, bool abandono, int hp_j, int hp_r,
                                    const EstadisticasDuelo& duelo) {
  if (!solicitud_.pendiente || Terminada()) return;
  auto& p = unidades_[piloto_idx_];
  auto& e = *PorPlaza(unidades_, solicitud_.plaza_rival);
  const int hp_entrada = solicitud_.hp_j;
  solicitud_ = {};
  if (abandono) {
    resumen_.terminada = true;
    resumen_.motivo_fin = "abandono";
    return;
  }
  // SB2 puntúa y paga cada duelo por separado (088770C0). Perder o empatar no da nada.
  if (victoria && !empate)
    Puntuar(resumen_, Componentes(hp_j, int(p.hp_max), int(e.hp_max), duelo), mision_->nivel_batalla + 1);
  else {
    resumen_.estrellas_salud = resumen_.estrellas_tiempo = resumen_.estrellas_tercero = 0;
    resumen_.puntos = resumen_.premio_base = 0;
    resumen_.rango_duelo = RangoAR::Ninguno;
  }
  cuadros_duelos_ += duelo.cuadros;
  resumen_.segundos_duelos = cuadros_duelos_ / 60;
  resumen_.combo_max = std::max(resumen_.combo_max, duelo.combo_max);
  // Cada intercepción repone la vida del jugador. La del mapa puede ser menor
  // que la de salida incluso después de recibir daño en este duelo.
  if (((!victoria && !empate) || hp_j < hp_entrada) && RivalReto(mision_->id, e.clave))
    oleadas_disparadas_[DanoRecibido(*mision_)] = true;
  p.hp = std::clamp(float(hp_j), 1.f, p.hp_max);
  e.hp = std::clamp(float(hp_r), 1.f, e.hp_max);
  if (empate) {
    Separar(p, 60);
    Separar(e, 60);
    if (!duelo_directo_) Despedir(e, p);
  } else {
    auto& caido = victoria ? e : p;
    auto& gana = victoria ? p : e;
    if (caido.reserves > 0) EmitirFx(Fx::Cura, caido.x, caido.z, 42);
    ResolverCaida(caido, gana, bolas_, bajas_aliadas_, enemigos_derrotados_);
    if (caido.activa)
      Despedir(caido, gana);
    else if (!duelo_directo_)
      PonerAviso(caido.clave, caido.nombre_es + " dejó el campo", caido.nombre_en + " left the field");
  }
  if (!p.activa) {
    for (size_t i = 0; i < unidades_.size(); ++i) {
      auto& u = unidades_[i];
      if (!u.activa || u.bando != 1) continue;
      if (auto* rival = PorPlaza(unidades_, u.combate_con_plaza)) Separar(*rival, 60);
      Separar(u, 0);
      u.en_retirada = false;
      std::swap(p.color, u.color);
      u.bando = 0;
      p.bando = 1;
      piloto_idx_ = foco_aliado_idx_ = int(i);
      clip_vuelo_ = cuadro_vuelo_ = cuadro_anterior_ = 0;
      clip_anterior_ = -1;
      velocidad_vuelo_ = 0;
      alabeo_ = desfase_camara_ = 0;
      EmitirFx(Fx::Cura, u.x, u.z, 42);
      break;
    }
  }
  ComprobarOleadas();
  ComprobarBolas();
  ComprobarFinMision();
}

ComponentesRango Componentes(int hp, int referencia, int hp_max_rival, const EstadisticasDuelo& d) {
  constexpr int salud[] = {5, 10, 30, 45, 60, 75, 90};
  constexpr int tiempo[] = {45, 50, 60, 75, 90, 120, 180};
  constexpr int combo[] = {4, 8, 12, 15, 18, 22, 25};
  const int pct = referencia > 0 ? int(100.0 * hp / referencia + .5) : 0;
  const int extra = 15 * std::max(0, (hp_max_rival - 3000) / 1000);
  int a = 0, b = 0, x = 0;
  for (int corte : salud) a += pct >= corte;
  for (int limite : tiempo) b += d.cuadros / 60 < limite + extra;
  for (int corte : combo) x += d.combo_max >= corte;
  x += (d.codigo_rival == 5) + 2 * (d.codigo_rival == 6) + d.indicador_jugador + (d.contador_rival != 0);
  return {a, b, x + std::min(7, x)};
}

void Puntuar(ResumenMision& r, ComponentesRango v, int n) {
  constexpr int factor[] = {25, 100, 110, 115, 120, 130};
  constexpr int umbral[] = {0, 1, 4, 8, 12, 16, 19};
  constexpr int coef[] = {0, 20, 25, 30, 35, 40, 45};
  n = std::clamp(n, 1, 5);
  auto estrellas = [n](int acumulado) { return std::clamp(acumulado / n, 0, 7); };
  r.estrellas_salud = estrellas(v.salud);
  r.estrellas_tiempo = estrellas(v.tiempo);
  r.estrellas_tercero = estrellas(v.tercero);
  const int suma = r.estrellas_salud + r.estrellas_tiempo + r.estrellas_tercero;
  r.puntos = std::min(21, suma * factor[n] / 100);
  int rango = 6;
  while (rango > 1 && r.puntos < umbral[rango]) --rango;
  r.rango_duelo = RangoAR(rango);
  r.premio_base = n * (r.puntos == 21 ? 1000 : r.puntos * coef[rango]);
}

// SB2 0882C51C: retos cumplidos y salud de las ciudades, de 0 a 7 estrellas cada uno.
void PuntuarCampo(ResumenMision& r, int retos) {
  constexpr int corte[] = {5, 10, 30, 45, 60, 75, 90};
  constexpr int umbral[] = {0, 0, 3, 7, 10, 12, 14};
  int niveles = 0;
  const int n = std::min<int>(r.ciudades_totales, int(r.ciudad_pct.size()));
  for (int i = 0; i < n; ++i)
    for (int c : corte) niveles += r.ciudad_pct[i] >= c;
  r.estrellas_mision = retos ? (r.retos_cumplidos * 7 + retos - 1) / retos : 0;
  r.estrellas_proteccion = n ? (niveles + n - 1) / n : 0;
  const int total = r.estrellas_mision + r.estrellas_proteccion;
  int rango = 6;
  while (rango > 1 && total < umbral[rango]) --rango;
  r.rango = RangoAR(rango);
  r.premio_campo = total * 100 + (total == 14 ? 100 : 0);
}

void SimMapa::ComprobarFinMision() {
  auto& r = resumen_;
  const auto& m = *mision_;
  r.ticks = ticks_;
  r.tiempo_s = int(ticks_ / 60);
  r.ciudades_totales = int(ciudades_.size());
  r.ciudades_vivas = 0;
  r.peor_ciudad_pct = 100;
  for (const auto& c : ciudades_) {
    if (c.hp > 0) ++r.ciudades_vivas;
    if (c.plaza >= 0 && c.plaza < 5) r.ciudad_pct[c.plaza] = Porcentaje(c);
    r.peor_ciudad_pct = std::min(r.peor_ciudad_pct, Porcentaje(c));
  }
  r.bolas_aliadas =
      int(std::count_if(bolas_.begin(), bolas_.end(), [](const auto& b) { return b.recogida; }));
  r.bajas_aliadas = bajas_aliadas_;
  r.enemigos_derrotados = enemigos_derrotados_;
  const auto& p = unidades_[piloto_idx_];
  r.hp_restante_pct = p.hp_max > 0 ? int(100.0 * p.hp / p.hp_max + .5) : 0;
  bool vacio = true;
  for (const auto& u : unidades_) {
    if (u.bando < 2) continue;
    if (u.activa) vacio = false;
    if (u.derrotada && u.clave == m.objetivo_clave && u.principal) ganador_por_bandera_ = true;
  }
  for (size_t i = 0; i < m.retos.size(); ++i) {
    const auto& reto = m.retos[i];
    if (!reto.tiempo_s || ticks_ > 60ULL * reto.tiempo_s) continue;
    int cantidad = 0;
    for (const auto& u : unidades_) {
      if (!u.derrotada || u.bando < 2) continue;
      if (m.id == 4 && reto.reto == 1)
        cantidad += u.plaza == reto.parametro;
      else if ((m.id == 19 || m.id == 38) && reto.reto <= 2)
        cantidad += u.clave != (m.id == 38 ? "bul" : reto.reto == 1 ? "bum" : "bus");
      else
        cantidad += u.clave == m.objetivo_clave || duelo_directo_ || m.objetivo_clave == "todos";
    }
    int meta = (m.id == 19 || m.id == 38) && reto.reto <= 2 ? reto.parametro : 1;
    if (cantidad >= meta) oleadas_disparadas_[Reto(m, i)] = true;
  }
  int meta = MetaBolas(m);
  bool objetivo = meta ? r.bolas_aliadas >= meta : (vacio || ganador_por_bandera_);
  bool tiempo = m.tiempo_s > 0 && ticks_ >= 60ULL * m.tiempo_s;
  if (!p.activa)
    r.motivo_fin = "bajas";
  else if (!ciudades_.empty() && !r.ciudades_vivas)
    r.motivo_fin = "ciudades_destruidas";
  else if (m.medidor_buu > 0 && medidor_buu_ >= m.medidor_buu)
    r.motivo_fin = "buu";
  else if (objetivo || (tiempo && !m.reloj_pierde)) {
    // El reloj de las cinco misiones temporizadas dispara el cierre y sus ramas.
    r.victoria = true;
    r.motivo_fin = objetivo ? "objetivo" : "tiempo";
  } else if (tiempo)
    r.motivo_fin = "tiempo";
  else
    return;
  r.terminada = true;
  solicitud_ = {};
  if (!r.victoria) return;
  for (const auto& rama : m.ramas_cond) {
    bool cumple = (rama.tipo == "tiempo_ge" && r.tiempo_s >= rama.valor) ||
                  (rama.tipo == "bolas_aliadas_le" && r.bolas_aliadas <= rama.valor);
    if (rama.tipo == "ciudad_pct_le")
      for (const auto& c : ciudades_)
        if ((rama.param == -1 || rama.param == c.plaza) && Porcentaje(c) <= rama.valor) cumple = true;
    auto& destinos = r.nodos_rama_abiertos;
    if (cumple && rama.nodo_destino >= 0 &&
        std::find(destinos.begin(), destinos.end(), rama.nodo_destino) == destinos.end())
      destinos.push_back(rama.nodo_destino);
  }
  for (size_t i = 0; i < m.retos.size(); ++i) {
    const auto& reto = m.retos[i];
    bool cumple = false;
    if (reto.objetivo == "ciudad")
      cumple = r.ciudades_totales && r.peor_ciudad_pct >= reto.parametro;
    else if (reto.objetivo == "salud")
      cumple = r.hp_restante_pct >= reto.parametro;
    else if (reto.objetivo == "vivas")
      cumple = r.ciudades_vivas >= reto.parametro;
    else if (reto.objetivo == "guardia")
      cumple = !r.bajas_aliadas && r.hp_restante_pct >= reto.parametro;
    else if (reto.objetivo == "tiempo")
      cumple = r.ticks <= 60ULL * reto.parametro;
    // Compatibilidad con catálogos de mods sin objetivo explícito.
    else if (reto.tiempo_s > 0)
      cumple = oleadas_disparadas_[Reto(m, i)];
    else if (m.id == 13 || m.id == 17) {
      for (const auto& c : ciudades_)
        if (c.id_ciudad == 21) cumple = Porcentaje(c) >= reto.parametro;
    } else if (m.id == 34 || m.id == 37)
      cumple = r.hp_restante_pct >= reto.parametro;
    else if (m.id == 15)
      cumple = !oleadas_disparadas_[BolaEnemiga(m)];
    else if (m.id == 8 || m.id == 9 || m.id == 11 || m.id == 12 || m.id == 38)
      cumple = !oleadas_disparadas_[DanoRecibido(m)];
    else if (reto.parametro > 0 && reto.parametro <= 100)
      cumple = r.peor_ciudad_pct >= reto.parametro;
    else
      cumple = !r.bajas_aliadas;
    if (cumple || retos_prueba_) {
      ++r.retos_cumplidos;
      if (reto.clase == "carta")
        r.cartas_ganadas.push_back(reto.carta_id);
      else
        r.premio_retos = int(std::min<int64_t>(kMaxZenies, int64_t(r.premio_retos) + reto.cantidad));
    }
  }
  if (duelo_directo_)
    r.rango = r.rango_duelo;
  else
    PuntuarCampo(r, int(m.retos.size()));
  r.premio_zeni = std::min(kMaxZenies, r.premio_campo + r.premio_retos);
}

void SimMapa::Paso(const EntradaMapa& entrada) {
  if (!mision_ || Terminada() || solicitud_.pendiente) return;
  // SB2 0882a85c: la cámara visita a cada refuerzo con el combate parado.
  // El binario cuenta 60 ticks más las transiciones; en pantalla son 1,5 s.
  if (const int r = Refuerzo(); r >= 0) {
    if (!unidades_[r].activa || ++refuerzo_t_ >= 90) {
      refuerzos_.erase(refuerzos_.begin());
      refuerzo_t_ = 0;
    }
    return;
  }
  // Despedido: sin mando hasta que se detiene.
  const bool sin_mando = unidades_[piloto_idx_].despido > 0;
  if (sin_mando) velocidad_vuelo_ = 0;
  const EntradaMapa in = sin_mando ? EntradaMapa{} : entrada;
  ++ticks_;
  if (aviso_ticks_ > 0) --aviso_ticks_;
  std::erase_if(fx_, [](auto& fx) { return ++fx.edad >= fx.duracion; });
  for (auto& u : unidades_) {
    if (u.espera_combate > 0 && --u.espera_combate == 0) u.en_retirada = false;
    if (u.despido <= 0) continue;
    const float t = float(render::kDespidoTicks - u.despido--);
    const float paso = render::AvanceDespido(t + 1) - render::AvanceDespido(t);
    u.x += u.despido_x * paso;
    u.z += u.despido_z * paso;
    LimitarPosicion(&u.x, &u.z);
  }
  if (duelo_directo_) {
    ComprobarFinMision();
    if (!Terminada()) ComprobarIntercepcionJugador();
    return;
  }

  auto siguiente = [&](int desde, bool aliado) {
    int tam = int(unidades_.size());
    for (int i = 1; i <= tam; ++i) {
      int j = (desde + i) % tam;
      const auto& u = unidades_[j];
      if (u.activa && !u.en_retirada && (u.bando < 2) == aliado) return j;
    }
    return desde;
  };
  if (in.cambiar_foco_aliado && !in.lt_pilota) {
    // SB2: el foco recorre los aliados activos con panel de seguimiento; el control no cambia.
    const int desde = foco_aliado_idx_ >= 0 && size_t(foco_aliado_idx_) < unidades_.size() ? foco_aliado_idx_ : piloto_idx_;
    foco_aliado_idx_ = siguiente(desde, true);
    const auto& f = unidades_[foco_aliado_idx_];
    if (foco_aliado_idx_ != piloto_idx_)
      PonerAviso(f.clave, "Siguiendo a tu aliado", "Tracking ally");
  } else if (in.cambiar_foco_aliado) {
    int nuevo = siguiente(piloto_idx_, true);
    if (nuevo != piloto_idx_) {
      auto& antes = unidades_[piloto_idx_];
      auto& ahora = unidades_[nuevo];
      if (auto* e = PorPlaza(unidades_, ahora.combate_con_plaza)) Separar(*e, 0);
      Separar(ahora, 0);
      antes.ia_timer = 0;
      std::swap(antes.bando, ahora.bando);
      std::swap(antes.color, ahora.color);
      piloto_idx_ = foco_aliado_idx_ = nuevo;
      clip_vuelo_ = cuadro_vuelo_ = 0;
      clip_anterior_ = -1;
      cuadro_anterior_ = 0;
      velocidad_vuelo_ = 0;
      alabeo_ = desfase_camara_ = 0;
    }
  }
  if (in.cambiar_foco_enemigo) foco_enemigo_idx_ = siguiente(foco_enemigo_idx_, false);
  auto& p = unidades_[piloto_idx_];
  if (const int i = in.transferir_senzu ? AliadoParaSenzu() : -1; i >= 0) {
    auto& a = unidades_[i];
    --p.reserves;
    ++a.reserves;
    EmitirFx(Fx::Cura, a.x, a.z);
    PonerAviso(a.clave, "¡Semilla recibida!", "Senzu received!");
  }
  if (in.cambiar_camara) cam_modo_ = (cam_modo_ + 1) % 3;
  if (in.alternar_hud_completo) mostrar_hud_completo_ = !mostrar_hud_completo_;
  if (in.alternar_hud_enemigos) mostrar_hud_enemigos_ = !mostrar_hud_enemigos_;
  radar_pulso_ = std::max(0.f, radar_pulso_ - kDt);
  if (in.radar) {
    radar_pulso_ = 1;
    EmitirFx(Fx::Radar, p.x, p.z, 60);
    for (auto& b : bolas_) b.descubierta = true;
  }
  // 821C5F78 y 821C5A48. Se avanza con el rumbo anterior al giro.
  // Paso fijo a 60 Hz. La velocidad de ficha da la escala del bioma de AR.
  const float anterior = rumbo_ * radian;
  const float x = EjeVuelo(in.dir_x);
  const float giro = x != 0 ? x : EjeVuelo(-in.girar_yaw);
  float avance = -EjeVuelo(in.dir_z);
  ConsumirKi(p, avance > 0, in.dash);
  const int delta = int(giro * (p.volando_rapido ? kGiroRapido : kGiroCrucero));
  rumbo_ = (rumbo_ - delta) & 65535;
  // La cámara aguanta el primer segundo del despido de un rival y luego vuelve detrás del piloto.
  const bool mirar = std::any_of(unidades_.begin(), unidades_.end(), [](auto& u) {
    return u.bando >= 2 && u.despido > render::kDespidoTicks / 2;
  });
  desfase_camara_ = (int16_t(desfase_camara_ - delta) * (mirar ? 16 : 15)) >> 4;
  cam_yaw_ = int16_t(rumbo_ - desfase_camara_) * radian;
  if (avance < 0) avance *= .8f;
  const float objetivo = avance * std::abs(avance) *
                         (p.volando_rapido ? p.velocidad_dash : p.velocidad_base);
  // +192 del estado original. El banco de vuelo conserva el arranque y el frenado.
  int clip = avance < 0 ? 4 : avance > 0 ? 2 : 0;
  if (avance > .5f && (clip_vuelo_ == 0 || (clip_vuelo_ == 1 && cuadro_vuelo_ < kCuadrosArranque)))
    clip = 1;
  else if (avance > 0 && p.volando_rapido)
    clip = 5;  // índice 12 del banco
  else if (!avance && (clip_vuelo_ == 1 || clip_vuelo_ == 2 || clip_vuelo_ == 5 ||
                        (clip_vuelo_ == 3 && cuadro_vuelo_ < kCuadrosFrenado)))
    clip = 3;
  if (clip != clip_vuelo_) {
    clip_anterior_ = clip_vuelo_;
    cuadro_anterior_ = cuadro_vuelo_;
  }
  cuadro_vuelo_ = clip == clip_vuelo_ ? cuadro_vuelo_ + 1 : 0;
  clip_vuelo_ = clip;
  if (clip == 3)
    velocidad_vuelo_ *= kFrenoVuelo;  // 821C584C, estado 4
  else
    velocidad_vuelo_ = p.volando_rapido ? std::max(objetivo, velocidad_vuelo_ * .98f) : objetivo;
  p.vx = -std::sin(anterior) * velocidad_vuelo_ / EscalaX();
  p.vz = -std::cos(anterior) * velocidad_vuelo_ / EscalaZ();
  p.x += p.vx;
  p.z += p.vz;
  p.obj_x = rumbo_ * radian + std::numbers::pi_v<float>;
  alabeo_ += ((p.volando_rapido ? int(2048 * giro) : 0) - alabeo_) >> 3;
  p.obj_z = alabeo_ * radian;
  LimitarPosicion(&p.x, &p.z);
  ActualizarImpactos();
  ComprobarBolas();
  // El piloto interrumpe una pareja antes de que pueda lanzar otro ataque.
  ComprobarIntercepcionJugador();
  if (solicitud_.pendiente) {
    ComprobarFinMision();
    return;
  }
  ActualizarIAUnidades(in);
  ActualizarAutocombates();
  ComprobarOleadas();
  ComprobarBolas();
  if (++paso_periodico_ == 25) {
    paso_periodico_ = 0;
    ActualizarCiudades();
  }
  // Sin fórmula acreditada, el medidor consume una unidad por segundo activo.
  if (medidor_buu_ >= 0 && ticks_ % 60 == 0) ++medidor_buu_;
  ComprobarFinMision();
}

EntradaMapa SimMapa::SugerirEntradaBot(bool buscar_bolas) const {
  EntradaMapa in;
  if (!mision_ || Terminada() || solicitud_.pendiente || duelo_directo_) return in;
  const auto& p = unidades_[piloto_idx_];
  in.radar = ticks_ % 180 == 0;
  bool peligro = std::any_of(ciudades_.begin(), ciudades_.end(), [](const auto& c) {
    return c.bajo_ataque && !c.destruida && Porcentaje(c) < 70;
  });
  in.aplicar_orden = ticks_ % 120 == 0;
  in.aliado_orden = -1;
  in.orden = peligro ? Orden::DefenderCiudad : Orden::Atacar;
  float mejor = 1e9f;
  auto objetivo = [&](float x, float z, float prioridad) {
    float dx = (x - p.x) * EscalaX(), dz = (z - p.z) * EscalaZ();
    float d = std::hypot(dx, dz);
    if (d + prioridad >= mejor) return;
    mejor = d + prioridad;
    in.dash = d > kContacto;
    if (d == 0) {
      in.dir_x = in.dir_z = 0;
      return;
    }
    // El piloto sólo mueve la palanca. Gira antes de acelerar hacia el objetivo.
    float error = std::remainder(std::atan2(-dx, -dz) - rumbo_ * radian, 65536.f * radian);
    // Medio paso de giro: con un umbral menor el rumbo oscilaría alrededor del objetivo.
    in.dir_x = std::abs(error) > kGiroCrucero * .5f * radian ? -std::copysign(1.f, error) : 0.f;
    in.dir_z = std::abs(error) < .35f ? -1.f : 0.f;
  };
  for (const auto& b : bolas_)
    if (buscar_bolas && !b.recogida) objetivo(b.x, b.z, -40000);
  for (const auto& e : unidades_) {
    if (e.bando < 2 || !e.activa || e.en_retirada) continue;
    float prioridad = e.principal && e.clave == mision_->objetivo_clave ? -6000.f : 0;
    for (const auto& c : ciudades_)
      if (!c.destruida && c.bajo_ataque && Porcentaje(c) < 50 && DistMundo(c.x, c.z, e.x, e.z) <= c.radio)
        prioridad -= 9000;
    objetivo(e.x, e.z, prioridad);
  }
  return in;
}

void SimMapa::ExportarVista(bool es, int id, int forma, render::MapaVista* out) const {
  if (!out) return;
  auto& v = *out;
  v = {};
  if (!mision_) return;
  const auto& p = unidades_[piloto_idx_];
  v.espanol = es;
  v.mapa_fisico = BiomaId();
  v.bioma = static_cast<render::BiomaMapa>(v.mapa_fisico);
  v.jugador_b3_id = id;
  v.jugador_b3_forma = forma;
  v.jugador_b3_clip = clip_vuelo_;
  v.tiempo_clip = cuadro_vuelo_ * kDt;
  if (cuadro_vuelo_ < 7) {
    v.clip_anterior = clip_anterior_;
    v.tiempo_anterior = (cuadro_anterior_ + cuadro_vuelo_) * kDt;
  }
  v.cam_x = v.jugador_x = p.x;
  v.cam_y = v.jugador_y = p.z;
  v.cam_yaw = cam_yaw_;
  v.cam_pitch = cam_pitch_;
  v.cam_modo = cam_modo_;
  v.zoom = cam_modo_ == 0 ? 1.f : cam_modo_ == 1 ? .75f : .5f;
  v.jugador_giro = p.obj_x;
  v.jugador_inclinacion = p.obj_z;
  v.reloj_anim = ticks_ * kDt;
  v.tiempo_max = float(mision_->tiempo_s);  // como SB2: sin límite de misión no hay reloj
  v.tiempo_restante = std::max(0.f, v.tiempo_max - v.reloj_anim);
  v.medidor_buu = medidor_buu_;
  if (medidor_buu_ >= 0) v.medidor_buu_max = float(mision_->medidor_buu);
  v.radar_pulso = radar_pulso_;
  v.senzu_aliados = SenzuAliados();
  v.senzu_enemigos = SenzuEnemigos();
  v.clave_lider_aliado = p.clave;
  v.forma_lider_aliado = p.forma;
  v.pausa = solicitud_.pendiente;
  v.mostrar_hud_enemigos = mostrar_hud_enemigos_;
  v.mostrar_hud_completo = mostrar_hud_completo_;
  v.titulo_mision = es ? mision_->titulo_es : mision_->titulo_en;
  v.objetivo_texto = es ? mision_->objetivo_es : mision_->objetivo_en;
  if (aviso_ticks_) {
    v.aviso_comlink = es ? aviso_comlink_es_ : aviso_comlink_en_;
    v.aviso_hablante = aviso_hablante_;
  }
  auto nombre = [es](const auto& u) -> const std::string& { return es ? u.nombre_es : u.nombre_en; };
  for (const auto& c : ciudades_) {
    ++v.ciudades_totales;
    if (c.hp > 0) ++v.ciudades_vivas;
    v.alerta_ciudad |= c.bajo_ataque;
    v.ciudades.push_back({c.id_ciudad, nombre(c), c.x, c.z, c.hp, c.hp_max, Porcentaje(c), c.bajo_ataque,
                          c.hp <= 0, c.curando});
  }
  if (const int r = Refuerzo(); r >= 0) {
    v.refuerzo = unidades_[r].plaza;
    v.refuerzo_s = refuerzo_t_ * kDt;
  }
  for (size_t i = 0; i < unidades_.size(); ++i) {
    const auto& u = unidades_[i];
    if (!u.activa) continue;
    if (int(i) == foco_enemigo_idx_) v.foco_enemigo_idx = int(v.unidades.size());
    if (int(i) == foco_aliado_idx_ && foco_aliado_idx_ != piloto_idx_) v.foco_aliado_idx = int(v.unidades.size());
    if (u.bando >= 2) {
      ++v.enemigos_vivos;
      if (u.principal || v.clave_lider_enemigo.empty()) {
        v.clave_lider_enemigo = u.clave;
        v.forma_lider_enemigo = u.forma;
      }
    }
    auto& a = v.unidades.emplace_back();
    a.id = u.plaza;
    a.forma_ar = u.forma;
    a.clave = u.clave;
    a.nombre = nombre(u);
    a.bando = u.bando;
    a.x = u.x;
    a.y = u.z;
    a.vx = u.vx;
    a.vy = u.vz;
    if (u.tiene_obj) {
      a.objetivo_x = u.obj_x;
      a.objetivo_y = u.obj_z;
    }
    a.tiene_objetivo = u.tiene_obj;
    a.hp = u.hp;
    a.hp_max = u.hp_max;
    a.ki = u.ki;
    a.ki_max = KiMax();
    a.reservas = u.reserves;
    a.bloqueo_ki = u.bloqueo_ki;
    a.orden = u.orden;
    a.volando_rapido = u.volando_rapido;
    if (u.despido > 0) {
      a.despido = render::kDespidoTicks - u.despido;
      a.despido_x = u.despido_x;
      a.despido_y = u.despido_z;
    }
    a.en_combate = u.combate_con_plaza >= 0;
    a.curando = u.curando && !a.en_combate && !u.en_retirada;
    a.pidiendo_sos = u.bando == 1 && u.hp < .35f * u.hp_max;
    a.oculta_radar = u.oculta_radar;
    a.color_acento = u.color;
    a.iniciales = u.clave;
    if (!a.en_combate || u.bando != 1) continue;
    const auto* e = PorPlaza(unidades_, u.combate_con_plaza);
    if (!e) continue;
    auto& batalla = v.batallas_curso.emplace_back();
    batalla.forma_aliado = u.forma;
    batalla.forma_enemigo = e->forma;
    batalla.aliado_clave = u.clave;
    batalla.aliado_nombre = a.nombre;
    batalla.enemigo_clave = e->clave;
    batalla.enemigo_nombre = nombre(*e);
    batalla.hp_aliado_pct = u.hp / u.hp_max;
    batalla.hp_enemigo_pct = e->hp / e->hp_max;
    batalla.balance = batalla.hp_aliado_pct / (batalla.hp_aliado_pct + batalla.hp_enemigo_pct);
    batalla.sos = a.pidiendo_sos;
  }
  for (const auto& b : bolas_) {
    ++v.bolas_totales;
    if (b.recogida) ++v.bolas_recogidas;
    v.bolas.push_back({b.estrella, b.x, b.z, b.descubierta, b.recogida});
  }
  for (const auto& fx : fx_) v.fx.push_back({fx.tipo, fx.x, fx.z, float(fx.edad) / fx.duracion});
}

uint64_t SimMapa::Huella() const {
  uint64_t hash = 14695981039346656037ULL;
  auto byte = [&](uint8_t b) { hash = (hash ^ b) * 1099511628211ULL; };
  auto valor = [&](uint64_t x) {
    for (int i = 0; i < 8; ++i, x >>= 8) byte(uint8_t(x));
  };
  auto real = [&](float x) { valor(std::bit_cast<uint32_t>(x)); };
  auto cadena = [&](const std::string& s) {
    valor(s.size());
    for (auto c : s) byte(uint8_t(c));
  };
  valor(mision_ ? mision_->id : 0);
  valor(mision_ ? mision_->nivel_batalla : 0);
  valor(ticks_);
  valor(rng_);
  valor(cuadros_duelos_);
  valor(resumen_.premio_base);
  valor(resumen_.combo_max);
  valor(piloto_idx_);
  valor(foco_enemigo_idx_);
  valor(paso_periodico_);
  valor(paso_autobatalla_);
  valor(int(dificultad_));
  valor(mostrar_hud_completo_);
  valor(mostrar_hud_enemigos_);
  valor(clip_vuelo_);
  valor(cuadro_vuelo_);
  valor(rumbo_);
  valor(desfase_camara_);
  valor(alabeo_);
  real(velocidad_vuelo_);
  real(cam_yaw_);
  valor(cam_modo_);
  real(radar_pulso_);
  real(medidor_buu_);
  valor(solicitud_.pendiente);
  valor(solicitud_.plaza_rival);
  for (const auto& u : unidades_) {
    valor(u.plaza);
    cadena(u.clave);
    valor(u.forma);
    valor(u.bando);
    valor(u.activa);
    valor(u.derrotada);
    real(u.x);
    real(u.z);
    real(u.vx);
    real(u.vz);
    real(u.hp);
    real(u.hp_max);
    real(u.ki);
    real(u.bloqueo_ki);
    valor(u.reserves);
    valor(u.ia_id);
    valor(u.ia_timer);
    valor(u.estado_ia);
    valor(int(u.orden));
    valor(u.en_retirada);
    valor(u.ataque_auto);
    valor(u.defensa_auto);
    valor(u.potencia_ciudad);
    valor(u.objetivo_plaza);
    valor(u.objetivo_ciudad);
    real(u.obj_x);
    real(u.obj_z);
    valor(u.tiene_obj);
    valor(u.combate_con_plaza);
    valor(u.espera_combate);
    valor(u.despido);
    valor(u.paso_ataque_ciudad);
    valor(u.rafaga_ciudad);
    for (int s : u.stats) valor(s);
  }
  for (const auto& c : ciudades_) {
    valor(c.plaza);
    real(c.hp);
    valor(c.bajo_ataque);
    valor(c.aviso_bajo30);
  }
  for (const auto& b : bolas_) {
    valor(b.estrella);
    valor(b.portador_plaza);
    real(b.x);
    real(b.z);
    valor(b.descubierta);
  }
  for (const auto& i : impactos_) {
    valor(i.ciudad_idx);
    valor(i.dano);
    valor(i.ticks_restantes);
  }
  for (bool b : oleadas_disparadas_) byte(b);
  valor(resumen_.terminada);
  valor(resumen_.victoria);
  cadena(resumen_.motivo_fin);
  valor(int(resumen_.rango));
  valor(refuerzos_.size() * 100 + refuerzo_t_);
  valor(resumen_.premio_zeni);
  for (const auto& id : resumen_.cartas_ganadas) cadena(id);
  for (int id : resumen_.nodos_rama_abiertos) valor(id);
  return hash;
}
}  // namespace dbz3::another_road
