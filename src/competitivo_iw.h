// SPDX-License-Identifier: MIT
// Perfil competitivo US. Controles de aislamiento del laboratorio: no viajan por la red.
#pragma once
#include "comp_estado.h"

REXCVAR_DEFINE_BOOL(dbz3_comp_iw_manual, false, "DBZ3/Pruebas", "Competitivo local: elegir bloques en vez del perfil completo");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_forma, false, "DBZ3/Pruebas", "Competitivo manual: abajo + E para transformar");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_definitiva, false, "DBZ3/Pruebas", "Competitivo manual: arriba + E para la definitiva");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_l1, false, "DBZ3/Pruebas", "Competitivo manual: carga y persecucion con L1");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_guardia, false, "DBZ3/Pruebas", "Competitivo manual: guardia de aura con G + L1");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_burst, false, "DBZ3/Pruebas", "Competitivo manual: activar Aura Burst con L2");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_fatiga, false, "DBZ3/Pruebas", "Competitivo manual: fatiga por dano, recuperacion y umbral IW");
REXCVAR_DEFINE_BOOL(dbz3_comp_iw_defensa, false, "DBZ3/Pruebas", "Competitivo manual: teleport direccional y defensa en Burst");

namespace dbz3::combate::iw {
// Solo se consulta tras Competitivo(). Online el bit 0x20 significa siempre el perfil completo,
// incluso si un probador deja un subconjunto seleccionado en su TOML.
inline bool PerfilCompleto() {
  return !REXCVAR_GET(dbz3_comp_iw_manual) || dbz3::net::Session::Get().active();
}
inline bool Forma()      { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_forma); }
inline bool Definitiva() { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_definitiva); }
inline bool L1()         { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_l1); }
inline bool Guardia()    { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_guardia); }
inline bool L2()         { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_burst); }
inline bool Fatiga()     { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_fatiga); }
inline bool Defensa()    { return PerfilCompleto() || REXCVAR_GET(dbz3_comp_iw_defensa); }
}  // namespace dbz3::combate::iw
