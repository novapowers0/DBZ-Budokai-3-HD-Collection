// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "datos.h"
#include "orden_campo.h"

namespace dbz3::another_road {

enum class RangoAR : int {
  Ninguno = 0,
  D = 1,
  C = 2,
  B = 3,
  A = 4,
  S = 5,
  Z = 6,
};

enum class DificultadAR : int {
  Facil = 0,
  Normal = 1,
  Dificil = 2,
  Z = 3,
};

inline const char* RangoTexto(RangoAR r) {
  switch (r) {
    case RangoAR::Z: return "Z";
    case RangoAR::S: return "S";
    case RangoAR::A: return "A";
    case RangoAR::B: return "B";
    case RangoAR::C: return "C";
    case RangoAR::D: return "D";
    default: return "-";
  }
}

// Cuadricula 3x3 por personaje (fila 0=arriba, 1=centro, 2=abajo; col 0=izq, 1=centro, 2=der;
// slot = fila * 3 + col). Maqueta 2: 5 ranuras base abiertas (centro + filas inferior/media-izq)
// y el resto desbloqueables con Zenies.
struct TableroPersonaje {
  std::array<std::string, 9> casillas{};
  uint16_t ranuras_abiertas = 0x01D8;  // bits 3,4,6,7,8 activos al inicio; 0,1,2,5 con candado
};

struct BonosCombate {
  std::array<int, 3> ordinarios{};
  int especial = 0, defensa = 0;
  int prueba_especial = 10, prueba_extra = 10;
  // Exclusivos del combate nativo de C2 con el detalle desactivado.
  int dano_hecho_pct = 100, dano_recibido_pct = 100, armadura_pct = 0, ki_drena_pct = 0;
};

BonosCombate BonosDeFicha(int ataque, int defensa, const std::array<int, 9>& stats);
uint32_t AleatorioAR(uint64_t& semilla);
int DanoCombate(const BonosCombate& atacante, const BonosCombate& defensor, uint64_t& semilla);
struct EstadisticasDuelo {
  int cuadros = 0, combo_max = 0, codigo_rival = 0;
  bool indicador_jugador = false;
  int contador_rival = 0;
};
constexpr int kPrecioRanura = 5000;
constexpr int kMaxZenies = 999'999'999;
constexpr int kIndicesColeccion = 151;

struct EstadoNodo {
  bool disponible = false;
  bool superado = false;
  RangoAR mejor_rango = RangoAR::Ninguno;
};

class CampanaAR {
 public:
  void IniciarNueva(const CatalogoAR& cat, DificultadAR dif = DificultadAR::Normal);
  void ReiniciarPersonaje(const CatalogoAR& cat, const std::string& clave);

  bool EquiparCarta(const CatalogoAR& cat, const std::string& clave, int slot, const std::string& carta_id);
  void QuitarCarta(const std::string& clave, int slot);
  int Recomendar(const CatalogoAR& cat, const std::string& clave);
  int PrimeraCerrada(const std::string& clave) const;
  bool DesbloquearRanura(const std::string& clave, int slot, int coste_zeni = kPrecioRanura);
  uint32_t NivelesTienda() const { return niveles_tienda_; }
  void SetNivelesTienda(uint32_t mascara) { niveles_tienda_ = mascara; }
  bool EnTienda(const DefCarta& carta) const;
  int Coleccion(int indice) const;
  void SetColeccion(int indice, int estado);
  static int CapituloVenta(const DefCarta& carta);
  int Stock(const DefCarta& carta) const;
  bool ComprarCarta(const CatalogoAR& cat, const std::string& carta_id);
  void AgregarCarta(const std::string& carta_id, int cantidad = 1);
  int CopiasDisponibles(const std::string& carta_id) const;
  int CopiasTotales(const std::string& carta_id) const;

  // Evaluacion en 2 pasadas (1: refuerzos ortogonales -> 2: diagonales + atributo 9).
  // Los primeros 8 atributos se acotan a 99.
  std::array<int, 9> StatsPersonaje(const CatalogoAR& cat, const std::string& clave) const;
  int HpMaxPersonaje(const CatalogoAR& cat, const std::string& clave, int forma) const;
  BonosCombate BonosDeCombate(const CatalogoAR& cat, const std::string& clave, int forma) const;

  bool NodoDisponible(int cap, int nodo_id) const;
  bool NodoSuperado(int cap, int nodo_id) const;
  RangoAR MejorRango(int cap, int nodo_id) const;
  void RegistrarResultadoMision(const CatalogoAR& cat, int cap, int nodo_id, RangoAR rango, int premio_zeni,
                                const std::vector<std::string>& cartas_ganadas,
                                const std::vector<int>& nodos_rama_abiertos);
  void RegistrarInterludioVisto(const CatalogoAR& cat, int cap, int nodo_id);
  float PorcentajeCompletado(const CatalogoAR& cat) const;
  // Post-game: un final del último capítulo ya superado. Entonces cada plaza del equipo admite a cualquier personaje.
  bool PostJuego(const CatalogoAR& cat) const;

  // Accesores de estado para guardado e interfaz
  DificultadAR Dificultad() const { return dificultad_; }
  void SetDificultad(DificultadAR d) { dificultad_ = d; }
  int Zenies() const { return zenies_; }
  // Aceptar también el saldo de guardados v1 anteriores al tope.
  void SetZenies(int z) { zenies_ = std::clamp(z, 0, kMaxZenies); }
  void AddZenies(int dz);
  int CapituloMax() const { return capitulo_max_; }
  void SetCapituloMax(int c);
  const std::array<std::string, 3>& Equipo() const { return equipo_; }
  void SetEquipo(const std::array<std::string, 3>& eq) { equipo_ = eq; }
  OrdenCampo OrdenInicial(const std::string& clave) const {
    auto it = ordenes_.find(clave);
    return it == ordenes_.end() ? OrdenCampo::Atacar : it->second;
  }
  void SetOrdenInicial(const std::string& clave, OrdenCampo orden) {
    if (orden == OrdenCampo::Atacar) ordenes_.erase(clave);
    else if (int(orden) > 0 && int(orden) < kOrdenesCampo) ordenes_[clave] = orden;
  }
  const auto& OrdenesIniciales() const { return ordenes_; }
  int FormaElegida(const std::string& clave) const {
    auto it = formas_elegidas_.find(clave);
    return it == formas_elegidas_.end() ? -1 : it->second;
  }
  void SetFormaElegida(const std::string& clave, int forma) { formas_elegidas_[clave] = forma; }
  const std::map<std::string, int>& Inventario() const { return inventario_; }
  void SetInventario(const std::map<std::string, int>& inv);
  const std::map<std::string, TableroPersonaje>& Tableros() const { return tableros_; }
  void SetTableros(const std::map<std::string, TableroPersonaje>& tb) { tableros_ = tb; }
  const TableroPersonaje* TableroDe(const std::string& clave) const;
  const std::map<int, EstadoNodo>& EstadosNodos() const { return nodos_; }
  void SetEstadosNodos(const std::map<int, EstadoNodo>& ns) { nodos_ = ns; }
  // City DF de SB2 (pantalla Capitulos): mejor % de ciudades en pie por mision superada.
  const std::map<int, int>& DefensaCiudad() const { return defensa_ciudad_; }
  void SetDefensaCiudad(const std::map<int, int>& d) { defensa_ciudad_ = d; }
  void RegistrarDefensaCiudad(int mision, int pct) {
    auto& v = defensa_ciudad_[mision];
    v = std::max(v, std::clamp(pct, 0, 100));
  }

  // Elección de carta tras un combate. La oferta se guarda antes de mostrarla y la semilla solo
  // avanza al elegir: cerrar el juego o recargar no cambia las cartas ni las duplica.
  uint64_t SemillaCartas() const { return semilla_cartas_; }
  void SetSemillaCartas(uint64_t s) { semilla_cartas_ = s & 0x7fffffffffffffffULL; }
  const std::vector<std::string>& OfertaCarta() const { return oferta_carta_; }
  void SetOfertaCarta(std::vector<std::string> ids) { oferta_carta_ = std::move(ids); }
  // Entrega la carta elegida, retira la oferta y avanza el sorteo. false = plaza vacía.
  bool ElegirOferta(int i);

  static constexpr int ClaveNodo(int cap, int nodo_id) { return cap * 100 + nodo_id; }

 private:
  DificultadAR dificultad_ = DificultadAR::Normal;
  int zenies_ = 0;  // SB2 0x089236E8: el reinicio total deja el dinero a 0; sólo el guardado lo recarga.
  int capitulo_max_ = 1;
  uint32_t niveles_tienda_ = 1;
  std::array<uint8_t, (kIndicesColeccion + 3) / 4> coleccion_{};
  std::array<std::string, 3> equipo_ = {"trf", "gok", "vgt"};
  std::map<std::string, OrdenCampo> ordenes_;
  std::map<std::string, int> formas_elegidas_;
  std::map<std::string, int> inventario_;
  std::map<std::string, TableroPersonaje> tableros_;
  std::map<int, EstadoNodo> nodos_;
  std::map<int, int> defensa_ciudad_;
  uint64_t semilla_cartas_ = 0;
  std::vector<std::string> oferta_carta_;
};

}  // namespace dbz3::another_road
