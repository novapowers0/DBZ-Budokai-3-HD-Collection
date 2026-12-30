// SPDX-License-Identifier: MIT
#pragma once

#include <string_view>

namespace dbz3::another_road::retratos {

// Lámina opcional del usuario. La imagen y su crédito se conservan enteros.
// Rectángulos semiabiertos en píxeles. Krilin en reposo mira a la izquierda.
// La forma procede del catálogo AR, antes del cambio de índices para combate.
inline constexpr char kLaminaSB2[] = "bustos/lamina_sb2";
inline constexpr int kAnchoLamina = 1384, kAltoLamina = 2000;
struct MarcoLamina {
  std::string_view clave;
  int forma;
  int x, y, finX, finY;
  constexpr bool MiraDerecha() const { return clave != "kll" || forma != 0; }
  constexpr int Ancho() const { return finX - x; }
  constexpr int Alto() const { return finY - y; }
  // El dibujo llega cortado en recto por la espalda. SB2 pega ese lado al borde de la pantalla.
  constexpr bool Cortado() const {
    return x == 0 || (clave == "ghf" && (forma == 0 || forma == 3)) || ((clave == "gtx" || clave == "frz") && forma == 1);
  }
};

inline constexpr MarcoLamina kPosesSB2[] = {
    // No seleccionar la variante señalada como CUSTOM ni los rótulos.
    {"gok", 0, 10, 7, 156, 261}, {"gok", 1, 172, 7, 317, 261},
    {"gok", 2, 338, 4, 481, 261}, {"gok", 3, 502, 5, 620, 261},
    {"gok", 4, 628, 20, 860, 261},
    {"ghl", 0, 13, 293, 135, 534}, {"ghl", 1, 164, 297, 315, 534},
    {"ghl", 2, 339, 296, 471, 534},
    // Gohan adulto y Gohan del Futuro tienen identidades distintas.
    {"ghm", 0, 504, 279, 649, 534}, {"ghm", 1, 680, 279, 786, 534},
    {"ghm", 2, 832, 278, 978, 534}, {"ghm", 3, 1006, 279, 1201, 534},
    {"vgt", 0, 33, 578, 151, 823}, {"vgt", 1, 167, 568, 343, 823},
    {"vgt", 2, 353, 568, 536, 823}, {"vgt", 3, 550, 567, 677, 823},
    // Chaqueta y espada. La armadura de campaña tiene su propia serie.
    {"trf", 0, 711, 578, 900, 823}, {"trf", 1, 910, 569, 1118, 823},
    {"gtx", 0, 12, 864, 132, 1097}, {"gtx", 1, 157, 840, 329, 1097},
    {"gtx", 2, 355, 841, 560, 1097}, {"ggt", 0, 593, 851, 721, 1097},
    {"vto", 0, 734, 862, 924, 1097}, {"vto", 1, 946, 843, 1149, 1097},
    {"kll", 0, 10, 1206, 196, 1421}, {"kll", 1, 206, 1209, 395, 1421},
    {"18g", 0, 445, 1176, 579, 1421}, {"pic", 0, 649, 1198, 826, 1421},
    {"pic", 1, 845, 1234, 1100, 1421},
    // El halo es una isla de píxeles independiente a partir de y=1167.
    {"pkh", 0, 1112, 1167, 1364, 1421},
    {"frz", 0, 13, 1495, 158, 1708}, {"frz", 1, 191, 1520, 384, 1708},
    {"cel", 0, 416, 1453, 609, 1708}, {"cel", 1, 623, 1453, 842, 1708},
    {"brl", 0, 865, 1452, 1093, 1708}, {"brl", 1, 1103, 1481, 1359, 1708},
    {"bul", 0, 14, 1788, 179, 1997}, {"coo", 0, 206, 1751, 359, 1997},
    {"coo", 1, 411, 1743, 598, 1997}, {"jnb", 0, 643, 1741, 823, 1997},
};

constexpr const MarcoLamina* BuscarLamina(std::string_view clave, int forma, std::string_view traje) {
  if (!traje.empty()) return nullptr;
  // La radio no comunica una transformación. El retrato identificativo
  // es la pose de presentación y nunca se escribe en la ficha o en el duelo.
  if (forma == -1 && (clave == "pkh" || clave == "gok" || clave == "ghm" ||
                      clave == "vgt" || clave == "gtx"))
    forma = 0;
  if (forma < 0) return nullptr;
  for (const auto& m : kPosesSB2)
    if (m.clave == clave && m.forma == forma) return &m;
  return nullptr;
}

static_assert([] {
  for (const auto& m : kPosesSB2) {
    if (m.x < 0 || m.y < 0 || m.finX > kAnchoLamina || m.finY > kAltoLamina ||
        m.Ancho() <= 0 || m.Alto() <= 0 || BuscarLamina(m.clave, m.forma, {}) != &m)
      return false;
  }
  return true;
}());
}  // namespace dbz3::another_road::retratos
