// SPDX-License-Identifier: MIT
#pragma once

#include <filesystem>
#include <string_view>
#include <array>
#include <cstdint>
#include "campana.h"

namespace dbz3::another_road::b3 {

struct ResolucionLuchador {
  int id_b3 = -1;  // sólo plaza física, nunca identidad de página
  int traje = 0;
  int forma = 0;
  bool es_mod = false;
  int proveedor = -1;  // identidad estable, incluso fuera de página
  int vuelo = -1;      // figura del mapa: la ficha nativa, kVueloMod + n o kVueloChaqueta
  bool Disponible() const { return id_b3 >= 0 || (es_mod && proveedor >= 64); }
};
ResolucionLuchador ResolverLuchador(const char* clave_ar, int forma_deseada);
void LeerProveedores();
int ProveedorDialogo(std::string_view clave);   // su identidad estable, o -1
int ModeloDialogo(std::string_view clave);  // el de un personaje instalado que habla sin ser luchador de AR (Babidi), o -1
int ModeloProveedor(int vuelo, int forma);  // entrada de data_cmn en mods/_roster, o -1
int HudProveedor(int proveedor, int forma);
int RetratoProveedor(std::string_view clave, int forma, bool derecha);
bool RequiereProveedor(std::string_view clave);
bool VincularDuelo(int& jugador, int& rival);  // sólo desde Launch del menú
bool TieneFichaB3(std::string_view clave);
int ResolverEscenario(const char* bioma_o_zona);

struct PedidoCombate {
  const char* jugador_clave = nullptr;
  int forma_j = 0, hp_j = 0, hp_max_j = 0;
  const char* rival_clave = nullptr;
  int forma_r = 0, hp_r = 0, hp_max_r = 0;
  const char* escenario = nullptr;
  int registro = -1;
  int tiempo_s = 0;
  BonosCombate jugador{}, rival{};
  uint64_t semilla = 0;
  bool resolver_dano = false;
  int caps[7] = {};
  int ncaps = -1;
  bool capsulas_custom = false;
  bool cielo_oscuro = false;
};

struct ResultadoCombate {
  bool listo = false, victoria = false, empate = false, abandono = false;
  int hp_jugador = 0, hp_rival = 0, razon = 0;
  EstadisticasDuelo estadisticas{};
  bool sin_plaza = false;
};

// Consumir el resultado anterior antes de pedir el siguiente combate.
bool LanzarCombate(const PedidoCombate& p);
bool CombateEnCurso();
// Forma por debajo de la que no se baja (rec+22) al lanzar; fuera de un duelo AR, la misma pedida.
int FormaMinima(int lado, int id, int forma);
// Llamar antes de orig en sub_820FEBA8, fuera del mutex de modos.
void NotificarFinCombate(int raw, int winner, int reason, int hp, int rival_hp);
bool TomarResultado(ResultadoCombate* out);

bool EditarCapsulas();
void CerrarEditor();
bool EditorActivo();
using Bandeja = std::array<uint16_t, 7>;
void ConfirmarBandeja(unsigned id, const Bandeja& caps);
bool LeerBandeja(unsigned id, Bandeja& caps);
void SonidoMenu(int id);
void MostrarGuardando();
std::filesystem::path RutaRecursos();
std::filesystem::path RutaGuardado();

}  // namespace dbz3::another_road::b3
