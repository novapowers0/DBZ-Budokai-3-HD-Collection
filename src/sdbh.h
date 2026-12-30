#pragma once
#include <cstdint>
#include <string>

namespace dbz3::sdbh {
void ReiniciarBancos();
void EsperarBancosCombate();
void Registrar(uint32_t id, const std::string& carpeta);
void VistaDefinitiva(uint8_t* base, bool dibujada);
void DevolverGiros(uint8_t* base);   // antes de la lógica: el giro del rival solo existe en el dibujo
}
