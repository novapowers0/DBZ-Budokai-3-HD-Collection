// SPDX-License-Identifier: MIT
#pragma once

namespace dbz3::another_road {
// Los valores también identifican los sectores de la rueda de órdenes.
enum class OrdenCampo : int { Atacar = 0, DefenderCiudad = 1, Patrullar = 2, Curarse = 3, Seguir = 4 };
inline constexpr int kOrdenesCampo = 5;
}  // namespace dbz3::another_road
