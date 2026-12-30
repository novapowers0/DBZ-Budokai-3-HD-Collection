// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
namespace dbz3::another_road::trunks20 {
// Un valor privado del dibujante. Nunca se envía al AFS o a la tabla de B3.
constexpr int kFigura = -20;
// Armadura saiyana que trae Budokai 3 (modelos 394 y 395). El traje 0 lleva chaqueta y espada.
constexpr int kTrajeNativo = 2;
int Traje();
void FalloCarga();
inline int Figura(int id, int forma) {
  return id == 8 && (forma == 0 || forma == 1) ? kFigura : -1;
}
bool ActorEnDuelo(int lado);
}  // namespace dbz3::another_road::trunks20
namespace dbz3::roster {
int IndiceTrunksAR();
bool ActivarTrunksAR(int traje);
void RestaurarTrunksAR();
bool TrunksARActivo();
void ConfigurarRemateAR(uint32_t cfg);
void CerrarRemateAR();
// SHA-256 del fichero, calculado una vez por sesión. Se repite solo si cambia de tamaño o de fecha.
std::string HuellaSesion(const std::filesystem::path& ruta);
}
namespace dbz3::sdbh {
bool PermitirRemateAR();
bool RegistrarRemateAR(unsigned lados);
void RetirarRemateAR();
}
