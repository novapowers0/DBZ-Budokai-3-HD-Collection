#pragma once

#include "roster_ext.h"

namespace dbz3::roster {

// Host only. Read after ApplyAtLaunch; never index the guest with a logical ID.
// A fixed cell has page == -1; otherwise request page and wait for ActiveGuestForLogical.
struct WheelEntry {
  int id, donor, page, costumes;
  std::string name, origin, mod;
  VirtualCell cell;
};
const std::vector<WheelEntry>& WheelExtras();
bool WideWheel();
// Textura del lateral rueda.bin. Su indice nunca se usa en el banco nativo.
constexpr int32_t kWheelDisk = 0x40000000;
std::vector<uint8_t> WheelIconRGBA(int32_t texture);  // 84 x 84 o vacio, hilo lector

// Solo para el dibujo guest. WheelExtras conserva las claves de disco completas.
constexpr uint32_t kWheelSprite = 0x7000;
constexpr uint32_t kWheelSpriteCount = 5 * 64;  // 4 imagenes de rueda/torneo y ojos por plaza fisica
static_assert(kWheelSprite + kWheelSpriteCount <= 0x8000);
uint32_t WheelSpriteKey(uint32_t texture);

}  // namespace dbz3::roster
