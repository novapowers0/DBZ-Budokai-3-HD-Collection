#pragma once
#include <cstdint>
#include <string>
namespace dbz3::ficha98 {
struct Personaje {
  std::string clave, nombre;
  int plaza = -1;
  explicit operator bool() const { return !clave.empty(); }
};
Personaje DelRoster(int guest);
void Panel(uint8_t* base, uint32_t ficha);
bool Seleccion(uint8_t* base, uint32_t datos, uint32_t slot, int guest, uint8_t* original);
void Cursor(uint8_t* base, uint32_t datos, int guest);
void Combate(uint8_t* base, uint32_t sel, bool historia);
} // namespace dbz3::ficha98
