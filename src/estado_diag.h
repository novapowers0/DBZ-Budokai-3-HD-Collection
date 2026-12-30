#pragma once
#ifdef _WIN32
#include <cstdint>
struct PPCContext;
namespace dbz3::estado {
bool Armar();  // una vez; solo pruebas locales
void Tick(PPCContext& ctx, uint8_t* base, int32_t& indice_mando);
void AvisarMapa();
}
#endif
