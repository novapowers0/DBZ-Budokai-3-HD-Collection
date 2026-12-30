// SPDX-License-Identifier: MIT
#include "campana.h"

#include <algorithm>
#include <charconv>
#include <numeric>

namespace dbz3::another_road {
namespace {
int Indice(const std::string& id) {
  if (id.size() != 4 || id[0] != 'C') return -1;
  int i = -1;
  auto fin = id.data() + id.size();
  auto r = std::from_chars(id.data() + 1, fin, i);
  return r.ec == std::errc{} && r.ptr == fin ? i : -1;
}

// SB2 0x08923A90..0x08923B44: casillas ABIERTAS por personaje (¬bloqueada & 0x1FF).
constexpr uint16_t kAbiertasIniciales[24] = {
    0x00EE, 0x00CB, 0x006B, 0x007C, 0x019E, 0x00FE, 0x019D, 0x0157,
    0x01BB, 0x010F, 0x0093, 0x01D5, 0x00AA, 0x0155, 0x0145, 0x0145,
    0x01AB, 0x00A2, 0x019E, 0x0017, 0x0150, 0x01CC, 0x0173, 0x01D8};

const DefNodoCapitulo* Nodo(const CatalogoAR& cat, int cap, int id) {
  if (const auto* c = cat.BuscarCapitulo(cap))
    for (const auto& n : c->nodos)
      if (n.id == id) return &n;
  return nullptr;
}

// STAGENODE (+3) distingue avance, final de rama y final con posjuego.
// El catálogo conserva es_final, pero no ese byte. Identificar las excepciones
// por capítulo e interludio original para no cambiar los capítulos propios.
enum class Cierre { Avance, Rama, PosJuego };
Cierre TipoCierre(int cap, const DefNodoCapitulo& n) {
  if (n.es_final && (n.banderas & 4)) {
    const int i = n.interludio_id;
    if ((cap == 1 && i == 2) || (cap == 2 && i == 6) ||
        (cap == 4 && (i == 10 || i == 11 || i == 12))) return Cierre::Rama;
    if ((cap == 2 && i == 5) || (cap == 7 && (i == 19 || i == 20))) return Cierre::PosJuego;
  }
  return Cierre::Avance;
}

void Avanzar(CampanaAR& partida, const CatalogoAR& cat, int cap, const DefNodoCapitulo& nodo,
             std::map<int, EstadoNodo>& estados, const std::vector<int>& ramas) {
  estados[CampanaAR::ClaveNodo(cap, nodo.id)].superado = true;
  if (cap == 1 && nodo.id == 0) partida.SetCapituloMax(partida.CapituloMax());
  auto abrir = [&](int id) {
    if (Nodo(cat, cap, id)) estados[CampanaAR::ClaveNodo(cap, id)].disponible = true;
  };
  // SB2 08835F34 sale al hallar la alternativa. Una repetición con
  // otro resultado permite abrir la otra ruta sin perder la anterior.
  bool alternativa = false;
  for (int id : nodo.siguientes_cond) {
    if (std::find(ramas.begin(), ramas.end(), id) == ramas.end()) continue;
    abrir(id);
    alternativa = true;
  }
  if (!alternativa)
    for (int id : nodo.siguientes) abrir(id);
  if (TipoCierre(cap, nodo) == Cierre::Avance &&
      (nodo.es_final || (nodo.siguientes.empty() && nodo.siguientes_cond.empty())) && cap < 7 &&
      Nodo(cat, cap + 1, 0)) {
    partida.SetCapituloMax(std::max(partida.CapituloMax(), cap + 1));
    estados[CampanaAR::ClaveNodo(cap + 1, 0)].disponible = true;
  }
}
}  // namespace

void CampanaAR::IniciarNueva(const CatalogoAR& cat, DificultadAR dif) {
  *this = CampanaAR{};
  dificultad_ = dif;
  for (const auto& p : cat.personajes) ReiniciarPersonaje(cat, p.clave);
  for (size_t i = 0; i < equipo_.size(); ++i)
    if (!cat.BuscarPersonaje(equipo_[i]))
      equipo_[i] = i < cat.personajes.size() ? cat.personajes[i].clave : "";
  for (const auto& c : cat.capitulos)
    for (const auto& n : c.nodos)
      nodos_[ClaveNodo(c.capitulo, n.id)].disponible = c.capitulo == 1 && n.id == 0;
}

void CampanaAR::ReiniciarPersonaje(const CatalogoAR& cat, const std::string& clave) {
  const auto* p = cat.BuscarPersonaje(clave);
  if (!p) return;
  TableroPersonaje tablero;
  tablero.ranuras_abiertas = p->id >= 0 && p->id < 24 ? kAbiertasIniciales[p->id] : uint16_t{0x01D8};
  tableros_[clave] = tablero;
}

const TableroPersonaje* CampanaAR::TableroDe(const std::string& clave) const {
  auto it = tableros_.find(clave);
  return it == tableros_.end() ? nullptr : &it->second;
}

int CampanaAR::CopiasTotales(const std::string& id) const {
  auto it = inventario_.find(id);
  return it == inventario_.end() ? 0 : it->second;
}

int CampanaAR::CopiasDisponibles(const std::string& id) const {
  int n = CopiasTotales(id);
  for (const auto& [clave, t] : tableros_)
    n -= static_cast<int>(std::count(t.casillas.begin(), t.casillas.end(), id));
  return std::max(0, n);
}

void CampanaAR::AgregarCarta(const std::string& id, int cantidad) {
  if (id.empty() || cantidad <= 0) return;
  const int i = Indice(id);
  if (!CopiasTotales(id) && Coleccion(i) < 2) SetColeccion(i, 2);
  inventario_[id] = std::min(30, CopiasTotales(id) + std::min(30, cantidad));
}

bool CampanaAR::ElegirOferta(int i) {
  if (i < 0 || i >= int(oferta_carta_.size())) return false;
  AgregarCarta(oferta_carta_[i], 1);
  oferta_carta_.clear();
  AleatorioAR(semilla_cartas_);
  SetSemillaCartas(semilla_cartas_);
  return true;
}

int CampanaAR::Coleccion(int i) const {
  if (i < 0 || i >= kIndicesColeccion) return 0;
  return (coleccion_[i / 4] >> (2 * (i % 4))) & 3;
}

void CampanaAR::SetColeccion(int i, int estado) {
  if (i < 0 || i >= kIndicesColeccion || estado < 0 || estado > 3) return;
  auto& v = coleccion_[i / 4];
  int shift = 2 * (i % 4);
  v = uint8_t((v & ~(3 << shift)) | (estado << shift));
}

void CampanaAR::SetInventario(const std::map<std::string, int>& inv) {
  inventario_ = inv;
  for (const auto& [id, n] : inv)
    if (n > 0 && Coleccion(Indice(id)) < 2) SetColeccion(Indice(id), 2);
}

void CampanaAR::AddZenies(int dz) {
  zenies_ = int(std::clamp<int64_t>(int64_t(zenies_) + dz, 0, kMaxZenies));
}

void CampanaAR::SetCapituloMax(int c) {
  capitulo_max_ = std::clamp(c, 1, 7);
  // SB2: el surtido se filtra por máscara de nivel (bit = nivel; arranque = 1 -> nivel 0).
  // Crecimiento propio (no demostrado en SB2) sin perder desbloqueos del guardado.
  const uint32_t hasta = capitulo_max_ >= 7 ? 13u : uint32_t(capitulo_max_ + 4);
  niveles_tienda_ |= (1u << hasta) - 1u;
}

bool CampanaAR::EnTienda(const DefCarta& c) const {
  // SB2 0x08900050: la carta aparece si el bit de su nivel está en la máscara DAT_08b1DD24.
  return c.precio_tienda > 0 && c.nivel >= 0 && c.nivel < 32 && (niveles_tienda_ & (1u << c.nivel));
}

int CampanaAR::CapituloVenta(const DefCarta& c) {
  // Las básicas están disponibles para el primer equipo. Las de coste cero son de reto.
  return std::clamp(c.nivel - 3 + int(c.categoria), 1, 7);
}

int CampanaAR::Stock(const DefCarta& c) const {
  // SB2 0x08906CAC/0x0890D1D4: único límite de compra = 30 copias poseídas (sin cupo por capítulo).
  return EnTienda(c) ? std::max(0, 30 - CopiasTotales(c.id)) : 0;
}

bool CampanaAR::ComprarCarta(const CatalogoAR& cat, const std::string& id) {
  const auto* c = cat.BuscarCarta(id);
  if (!c || !Stock(*c) || c->precio_tienda > zenies_ || CopiasTotales(id) >= 30) return false;
  zenies_ -= c->precio_tienda;
  AgregarCarta(id);
  return true;
}

int CampanaAR::PrimeraCerrada(const std::string& clave) const {
  if (auto* t = TableroDe(clave))
    for (int i = 0; i < 9; ++i)
      if (!(t->ranuras_abiertas & (1 << i))) return i;
  return -1;
}

int CampanaAR::Recomendar(const CatalogoAR& cat, const std::string& clave) {
  auto it = tableros_.find(clave);
  if (it == tableros_.end()) return 0;
  auto& t = it->second;
  int colocadas = 0;
  // Voraz: medir la ganancia con los enlaces y los topes reales de cada posición.
  // Nunca se desplazan las cartas ya elegidas ni se usan copias de otro tablero.
  for (;;) {
    auto valor = [&] {
      auto v = StatsPersonaje(cat, clave);
      return std::accumulate(v.begin(), v.end(), 0);
    };
    int mejor = valor(), pos = -1;
    std::string elegida;
    for (const auto& c : cat.cartas) {
      if (!CopiasDisponibles(c.id)) continue;
      for (int i : {4, 1, 3, 5, 7, 0, 2, 6, 8}) {
        if (!(t.ranuras_abiertas & (1 << i)) || !t.casillas[i].empty()) continue;
        t.casillas[i] = c.id;
        const int puntos = valor();
        t.casillas[i].clear();
        if (puntos > mejor) {
          mejor = puntos;
          elegida = c.id;
          pos = i;
        }
      }
    }
    if (pos < 0) return colocadas;
    t.casillas[pos] = elegida;
    ++colocadas;
  }
}

bool CampanaAR::DesbloquearRanura(const std::string& clave, int slot, int coste) {
  auto it = tableros_.find(clave);
  if (it == tableros_.end() || slot < 0 || slot >= 9 || coste < 0 || coste > zenies_ ||
      (it->second.ranuras_abiertas & (1 << slot)))
    return false;
  it->second.ranuras_abiertas |= 1 << slot;
  zenies_ -= coste;
  return true;
}

bool CampanaAR::EquiparCarta(const CatalogoAR& cat, const std::string& clave, int slot,
                             const std::string& id) {
  auto it = tableros_.find(clave);
  if (it == tableros_.end() || slot < 0 || slot >= 9 || !(it->second.ranuras_abiertas & (1 << slot)) ||
      !cat.BuscarCarta(id))
    return false;
  auto& actual = it->second.casillas[slot];
  if (actual != id && !CopiasDisponibles(id)) return false;
  actual = id;
  return true;
}

void CampanaAR::QuitarCarta(const std::string& clave, int slot) {
  auto it = tableros_.find(clave);
  if (it != tableros_.end() && slot >= 0 && slot < 9) it->second.casillas[slot].clear();
}

std::array<int, 9> CampanaAR::StatsPersonaje(const CatalogoAR& cat, const std::string& clave) const {
  std::array<int, 9> stats{}, ayudas{};
  const auto* t = TableroDe(clave);
  if (!t) return stats;
  const DefCarta* cartas[9]{};
  for (int i = 0; i < 9; ++i)
    if (t->ranuras_abiertas & (1 << i)) cartas[i] = cat.BuscarCarta(t->casillas[i]);

  constexpr int df[] = {-1, -1, 0, 1, 1, 1, 0, -1}, dc[] = {0, 1, 1, 1, 0, -1, -1, -1};
  using C = CategoriaCarta;
  for (auto pase : {C::RefuerzoOrtogonal, C::RefuerzoDiagonal}) {
    for (int i = 0; i < 9; ++i) {
      auto* c = cartas[i];
      if (!c || c->categoria != pase) continue;
      for (int d = 0; d < 8; ++d) {
        if (!(c->dirs_mask & (1 << d))) continue;
        int f = i / 3 + df[d], col = i % 3 + dc[d];
        if (f < 0 || f >= 3 || col < 0 || col >= 3) continue;
        int j = f * 3 + col;
        if (cartas[j] && cartas[j]->categoria != C::RefuerzoOrtogonal) ayudas[j] += c->puntos;
      }
    }
  }
  for (int i = 0; i < 9; ++i) {
    const auto* c = cartas[i];
    if (!c || c->categoria == C::RefuerzoOrtogonal) continue;
    int a = c->categoria == C::RefuerzoDiagonal ? 8 : c->atributo;
    if (a >= 0 && a <= 8) stats[a] += c->puntos + ayudas[i];
  }
  for (int i = 0; i < 8; ++i) stats[i] = std::clamp(stats[i], 0, 99);
  return stats;
}

int CampanaAR::HpMaxPersonaje(const CatalogoAR& cat, const std::string& clave, int forma) const {
  int base = 3000;
  if (const auto* p = cat.BuscarPersonaje(clave)) {
    for (const auto& f : p->formas) {
      if (!f.con_hp_base || f.hp_base <= 0) continue;
      if (f.forma == 0 || f.forma == forma) base = f.hp_base;
      if (f.forma == forma) break;
    }
  }
  return std::min(7000, base + 45 * StatsPersonaje(cat, clave)[0]);
}

uint32_t AleatorioAR(uint64_t& semilla) {
  uint64_t z = (semilla += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return static_cast<uint32_t>((z ^ (z >> 31)) >> 32);
}

BonosCombate BonosDeFicha(int a, int d, const std::array<int, 9>& s) {
  return {{a + 3 * s[3], a + 3 * s[4], a + 3 * s[5]}, 3 * (a + s[7] + s[8]),
          d + (s[2] + 1) / 2, 10 + s[1], 10 + s[6]};
}

int DanoCombate(const BonosCombate& a, const BonosCombate& d, uint64_t& semilla) {
  const int p = int(AleatorioAR(semilla) % 100) < a.prueba_especial
                    ? a.especial : a.ordinarios[AleatorioAR(semilla) % 3];
  int dano = p - d.defensa;
  if (int(AleatorioAR(semilla) % 100) < a.prueba_extra) dano += p + p / 5 - d.defensa;
  return std::max(10, dano);
}

BonosCombate CampanaAR::BonosDeCombate(const CatalogoAR& cat, const std::string& clave, int forma) const {
  const auto s = StatsPersonaje(cat, clave);
  const DefForma* ficha = nullptr;
  if (const auto* p = cat.BuscarPersonaje(clave))
    for (const auto& f : p->formas) {
      if (!f.con_hp_base || f.hp_base <= 0) continue;
      if (!ficha || f.forma == forma) ficha = &f;
      if (f.forma == forma) break;
    }
  auto b = ficha ? BonosDeFicha(ficha->ataque_auto, ficha->defensa_auto, s) : BonosDeFicha(100, 30, s);
  // Compatibilidad con la partida normal de C2. DanoCombate ignora estos cuatro campos.
  const int ajuste = 10 * (static_cast<int>(dificultad_) - 1);
  b.dano_hecho_pct = 100 - ajuste + (s[3] + s[4] + s[5] + s[7] + s[8]) / 5;
  b.dano_recibido_pct = 100 + ajuste - s[2] / 2;
  b.armadura_pct = s[2] / 4;
  b.ki_drena_pct = (s[1] + s[6]) / 4;
  return b;
}

bool CampanaAR::NodoDisponible(int cap, int id) const {
  auto it = nodos_.find(ClaveNodo(cap, id));
  return it != nodos_.end() && it->second.disponible;
}
bool CampanaAR::NodoSuperado(int cap, int id) const {
  auto it = nodos_.find(ClaveNodo(cap, id));
  return it != nodos_.end() && it->second.superado;
}
RangoAR CampanaAR::MejorRango(int cap, int id) const {
  auto it = nodos_.find(ClaveNodo(cap, id));
  return it == nodos_.end() ? RangoAR::Ninguno : it->second.mejor_rango;
}

void CampanaAR::RegistrarResultadoMision(const CatalogoAR& cat, int cap, int id, RangoAR rango, int premio,
                                         const std::vector<std::string>& cartas,
                                         const std::vector<int>& ramas) {
  auto* n = Nodo(cat, cap, id);
  if (!n || n->mision_id <= 0 || !NodoDisponible(cap, id) || rango == RangoAR::Ninguno) return;
  auto& mejor = nodos_[ClaveNodo(cap, id)].mejor_rango;
  mejor = std::max(mejor, rango);
  AddZenies(std::max(0, premio));
  for (const auto& carta : cartas)
    if (cat.BuscarCarta(carta)) AgregarCarta(carta);
  Avanzar(*this, cat, cap, *n, nodos_, ramas);
}

void CampanaAR::RegistrarInterludioVisto(const CatalogoAR& cat, int cap, int id) {
  auto* n = Nodo(cat, cap, id);
  if (n && n->interludio_id >= 0 && NodoDisponible(cap, id)) Avanzar(*this, cat, cap, *n, nodos_, {});
}

bool CampanaAR::PostJuego(const CatalogoAR& cat) const {
  int ultimo = 0;
  for (const auto& c : cat.capitulos) ultimo = std::max(ultimo, c.capitulo);
  // 088359D4 y 08835F34 activan 089230D4 también en el final de M6.
  for (const auto& c : cat.capitulos)
    for (const auto& n : c.nodos) {
      if (!n.es_final) continue;
      const auto tipo = TipoCierre(c.capitulo, n);
      if ((tipo == Cierre::PosJuego || (c.capitulo == ultimo && tipo == Cierre::Avance)) &&
          NodoSuperado(c.capitulo, n.id)) return true;
    }
  return false;
}

float CampanaAR::PorcentajeCompletado(const CatalogoAR& cat) const {
  int vistos = 0, total = 0;
  for (const auto& c : cat.capitulos)
    for (const auto& n : c.nodos) {
      ++total;
      if (NodoSuperado(c.capitulo, n.id)) ++vistos;
    }
  return total ? 100.0f * vistos / total : 0.0f;
}
}  // namespace dbz3::another_road
