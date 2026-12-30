// SPDX-License-Identifier: MIT
#pragma once

#include <filesystem>
#include <string>

#include "campana.h"
#include "datos.h"

namespace dbz3::another_road {

inline constexpr int kFormatoGuardado = 2;  // 1: hasta compilacion 4; 2: + defensa_ciudad

std::string SerializarCampana(const CampanaAR& c);
bool DeserializarCampana(const std::string& texto, const CatalogoAR& cat, CampanaAR* out, std::string* err);
// Deja la partida anterior en «ruta.bak».
bool GuardarCampanaArchivo(const CampanaAR& c, const std::filesystem::path& ruta, std::string* err);
// Si el principal falla prueba «ruta.bak» y aparta el dañado como .roto. Con true, err no vacío = aviso
// (copia recuperada o datos descartados; en ese caso el original queda en «ruta.original-…»).
bool CargarCampanaArchivo(const std::filesystem::path& ruta, const CatalogoAR& cat, CampanaAR* out, std::string* err);

}  // namespace dbz3::another_road
