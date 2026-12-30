// SPDX-License-Identifier: MIT
#pragma once

#include "cartas_texto.h"
#include "datos.h"

namespace dbz3::another_road::cartas_ui {

enum FiltroTienda { Surtido, Catalogo, Coleccion, kFiltros };
inline constexpr Rotulo kFiltroTexto[] = {EnVenta, Todas, EnColeccion};

enum class Estado { Disponible, SinSaldo, Agotada, Reto, Bloqueada };

// La disponibilidad sigue dependiendo de la máscara y el inventario de CampanaAR.
constexpr Estado EstadoVenta(int precio, bool enTienda, int stock, int saldo) {
  if (precio <= 0) return Estado::Reto;
  if (!enTienda) return Estado::Bloqueada;
  if (!stock) return Estado::Agotada;
  return precio > saldo ? Estado::SinSaldo : Estado::Disponible;
}

inline Rotulo EstadoTexto(Estado estado) {
  switch (estado) {
    case Estado::SinSaldo: return SinSaldo;
    case Estado::Agotada: return Agotada;
    case Estado::Reto: return Reto;
    case Estado::Bloqueada: return Bloqueada;
    case Estado::Disponible: return Comprar;
  }
  return Comprar;
}

constexpr bool Incluida(int filtro, bool enTienda, int copias) {
  return filtro == Catalogo || (filtro == Coleccion ? copias > 0 : enTienda);
}

inline std::string NombreCarta(int idioma, const DefCarta& carta) {
  if (idioma == 5 && !carta.nombre_es.empty()) return carta.nombre_es;
  if (Columna(idioma) == 0 && !carta.nombre_en.empty()) return carta.nombre_en;
  const auto atributo = static_cast<Rotulo>(carta.atributo);
  const auto nombre = carta.categoria == CategoriaCarta::RefuerzoOrtogonal ? Enlaces
      : carta.categoria == CategoriaCarta::RefuerzoDiagonal ? Definitiva
      : carta.atributo >= 0 && carta.atributo < int(AtributoAR::kTotal) ? atributo : Carta;
  return std::string(Tr(idioma, nombre)) + " +" + std::to_string(carta.puntos);
}

inline std::string DescCarta(int idioma, const DefCarta& carta) {
  if (idioma == 5 && !carta.desc_es.empty()) return carta.desc_es;
  if (Columna(idioma) == 0 && !carta.desc_en.empty()) return carta.desc_en;
  if (carta.categoria == CategoriaCarta::RefuerzoOrtogonal)
    return Efecto(idioma, EfectoEnlace, carta.puntos_vecinos);
  if (carta.categoria == CategoriaCarta::RefuerzoDiagonal)
    return Efecto(idioma, EfectoDefinitiva, carta.ataque_especial_pct, carta.puntos_vecinos);
  switch (static_cast<AtributoAR>(carta.atributo)) {
    case AtributoAR::Salud: return Efecto(idioma, EfectoSalud, carta.hp_antes_tope);
    case AtributoAR::Energia: return Efecto(idioma, EfectoKi, carta.puntos);
    case AtributoAR::Defensa: return Efecto(idioma, EfectoDefensa, carta.puntos);
    case AtributoAR::Cadena: return Efecto(idioma, EfectoCadena, carta.puntos * 3);
    case AtributoAR::Impacto: return Efecto(idioma, EfectoImpacto, carta.puntos * 3);
    case AtributoAR::Proyectil: return Efecto(idioma, EfectoProyectil, carta.puntos * 3);
    case AtributoAR::Persecucion: return Efecto(idioma, EfectoPersecucion, carta.puntos);
    case AtributoAR::Especial: return Efecto(idioma, EfectoEspecial, carta.puntos * 3);
    case AtributoAR::Definitiva: return Efecto(idioma, EfectoDefinitiva, carta.ataque_especial_pct, carta.puntos_vecinos);
    case AtributoAR::kTotal: break;
  }
  return carta.desc_en;
}

}  // namespace dbz3::another_road::cartas_ui
