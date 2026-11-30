#pragma once

#include <cstdint>

namespace dbz3::fusion::ki {
// Entry points used by the US/EU recompilation overlay. They do not change PPC registers.
void Start(uint8_t* base, uint32_t fighter, uint32_t back, uint32_t target);
void PreparaPotara(uint8_t* base, uint32_t fighter, uint32_t target);
bool Active(uint8_t* base, uint32_t fighter);
// 0 = original, 1 = omit discount, 2 = take the native timer-expired branch.
int Timer(uint8_t* base, uint32_t fighter);
void Spent(uint8_t* base, uint32_t fighter);
}
