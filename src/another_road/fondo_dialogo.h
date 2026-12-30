// SPDX-License-Identifier: MIT
#pragma once
#include <string_view>

namespace dbz3::another_road::dialogo {
// La noche cambia la iluminación. La misión y la escena eligen el lugar.
struct Fondo {
  const char* lugar;
  int alternativo;
  const char* panorama = nullptr;
};
constexpr Fondo Escenario(std::string_view lugar, bool noche, std::string_view escena, int cap) {
  // El recuerdo del escaparate es urbano, aunque se luche en la llanura.
  if (escena == "cap5_mis25_a" || escena == "cap5_mis25_b")
    return noche ? Fondo{"urbana", 6} : Fondo{"ciudad", 0};
  if (lugar.empty()) {
    if (escena == "cap2_int3_a" || escena == "cap2_int3_b") lugar = "canon";
    else if (escena == "cap3_int8_a" || escena == "cap3_int8_b") lugar = "islas";
    else if (escena == "cap4_int12_a" || escena == "cap4_int12_b") lugar = "namek";
    else if (cap == 4) return {"aldea", 4, "dlg_mesetas_verdes"};
    else if (cap == 3) return {"meseta", 2, "dlg_canon_ocaso"};
    else if (cap == 7) return {"otromundo", 5};
  }
  if (lugar == "otromundo") return {"otromundo", 5};
  if (lugar == "kaiosama") return {"kaiosama", 5};
  if (lugar == "islas") return {"islas", 3, "dlg_costa_azul"};
  if (lugar == "namek") return {"namek", 4, "dlg_mesetas_verdes"};
  if (lugar == "canon") return {"canon", 2, "dlg_canon_ocaso"};
  if (lugar == "llanura") return {"llanura", 1};
  return noche ? Fondo{"urbana", 6} : Fondo{"ciudad", 0};
}
}  // namespace dbz3::another_road::dialogo
