// SPDX-License-Identifier: MIT
// Aura IW sobre los emisores y los pases de luz de B3 HD US.
#include "comp_aura.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

#include <rex/hook.h>
#include "generated/dbz3_init.h"
#include "guest_region.h"

#if !defined(DBZ3_EU_VARIANT)
namespace dbz3::comp::aura {
namespace {
constexpr uint32_t kGestor = 0x823D6CF4;
constexpr uint32_t kAuras = 0x82322848;  // 820BAAB0: dos descriptores de 128 bytes

float F(uint8_t* base, uint32_t p) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(p))); }
void F(uint8_t* base, uint32_t p, float v) { REX_STORE_U32(p, std::bit_cast<uint32_t>(v)); }

// El reloj del combate se detiene con la pausa y retrocede con el rollback.
float Pulso(uint8_t* base, uint32_t mgr) {
  const float t = F(base, mgr + 35160);
  return std::isfinite(t) ? 0.5f + 0.5f * std::sin(t * 0.13f) : 0.5f;
}

// Mismo orden BGR y prioridades que 82111C78. Se deja sitio al destello de impacto.
// El mezclador 82111D58 resuelve las dos capas justo antes de iluminar el modelo.
void Luz(uint8_t* base, uint32_t x, bool escudo, float pulso) {
  constexpr uint32_t prioridad = 0x2000;
  uint32_t p = x + 6260;
  if (REX_LOAD_U32(p + 4) <= prioridad) {
    p += 16;
    if (REX_LOAD_U32(p + 4) <= prioridad) return;
  } else {
    std::memcpy(base + p + 16, base + p, 16);
  }
  F(base, p, (escudo ? 0.74f : 0.54f) + 0.12f * pulso);
  REX_STORE_U32(p + 4, prioridad);
  REX_STORE_U32(p + 8, escudo ? 0xFFCA6600u : 0xC8321400u);
  REX_STORE_U32(p + 12, escudo ? 0xFFFFDD00u : 0xC8646400u);
  REX_STORE_U32(x + 6256, std::min(2u, REX_LOAD_U32(x + 6256) + 1u));
}
}  // namespace

LuzScope::LuzScope(uint8_t* b, uint32_t fighter_x) : base(b), x(fighter_x) {
  if (dbz3::g_guest_eu || !base || !x) return;
  const uint32_t mgr = REX_LOAD_U32(kGestor);
  const uint32_t lado = REX_LOAD_U32(x + 4944);
  if (!mgr || lado > 1 || x != mgr + 2096 + 8240 * lado) return;
  const Estado a = Leer(base, lado);
  if (!a) return;
  std::memcpy(luces.data(), base + x + 6256, luces.size());
  Luz(base, x, a.escudo, Pulso(base, mgr));
  activo = true;
}

LuzScope::~LuzScope() {
  if (activo) std::memcpy(base + x + 6256, luces.data(), luces.size());
}
}  // namespace dbz3::comp::aura

// El motor elige el recurso de la forma y lo enlaza a cinco huesos (820B8A20).
// Activar su variante de carga solo durante el dibujo, sin cambiar la accion ni el ki.
// El bit 0x4 reserva el control para el guion. El 0x1 oculta el cuerpo.
REX_HOOK_RAW(sub_820B8208) {
  using namespace dbz3::comp::aura;
  const uint32_t lado = ctx.r3.u32;
  const Estado a = Leer(base, lado);
  if (!a) return __imp__sub_820B8208(ctx, base);
  const uint32_t tabla = REX_LOAD_U32(kAuras);
  if (!tabla || REX_LOAD_U16(tabla + 256) != 0) return __imp__sub_820B8208(ctx, base);
  const uint32_t p = tabla + lado * 128, flags = REX_LOAD_U32(p + 44);
  if ((flags & 5) || REX_LOAD_U8(p + 59) == 255) return __imp__sub_820B8208(ctx, base);
  const uint32_t brillo = REX_LOAD_U32(p + 40);
  REX_STORE_U32(p + 44, flags | 2u);
  F(base, p + 40, a.escudo ? 1.0f : 0.88f + 0.12f * Pulso(base, REX_LOAD_U32(kGestor)));
  __imp__sub_820B8208(ctx, base);
  REX_STORE_U32(p + 40, brillo);
  REX_STORE_U32(p + 44, flags);
}

// En este llamador r30 y r31 ya contienen las dos capas de particulas. B3 recarga
// sus cuatro canales en 820B8274..82B8 y aplica brillo y distancia desde 820B82D8.
// Conservar alfa, animacion, profundidad y la paleta fuente de cada transformacion.
REX_HOOK_RAW(sub_820B9360) {
  using namespace dbz3::comp::aura;
  const uint32_t lado = ctx.r3.u32, exterior = ctx.r30.u32, nucleo = ctx.r31.u32;
  const uint32_t descriptor = ctx.r29.u32;
  const bool emisor = ctx.lr == 0x820B82D8;
  __imp__sub_820B9360(ctx, base);
  if (!emisor || !descriptor || !exterior || !nucleo) return;
  const Estado a = Leer(base, lado);
  if (!a || descriptor != REX_LOAD_U32(kAuras) + lado * 128 ||
      (REX_LOAD_U32(descriptor + 44) & 7) != 2) return;
  auto tinte = [&](uint32_t capa, float rojo, float verde, float azul) {
    F(base, capa + 140, rojo);
    F(base, capa + 156, verde);
    F(base, capa + 172, azul);
  };
  if (a.escudo) {
    tinte(exterior, 0.30f, 0.85f, 1.0f);
    tinte(nucleo, 0.88f, 1.0f, 1.0f);
  } else {
    tinte(exterior, 0.08f, 0.26f, 1.0f);
    tinte(nucleo, 0.44f, 0.76f, 1.0f);
  }
}

// 820C21D8 compone el fondo del escenario antes de los luchadores y el HUD.
// El filtro de cinematica tiene prioridad. No usar 82111B38: paralizaria al rival.
REX_HOOK_RAW(sub_820C21D8) {
  using namespace dbz3::comp::aura;
  if (!Leer(base, 0).burn && !Leer(base, 1).burn) return __imp__sub_820C21D8(ctx, base);
  const uint32_t mgr = REX_LOAD_U32(kGestor);
  if (!mgr || REX_LOAD_U32(mgr + 35180) != 0 || REX_LOAD_U8(mgr + 35570))
    return __imp__sub_820C21D8(ctx, base);
  const uint32_t color = REX_LOAD_U32(mgr + 35176);
  REX_STORE_U32(mgr + 35176, 0x1E0D0600u);
  F(base, mgr + 35180, 0.27f + 0.04f * Pulso(base, mgr));
  __imp__sub_820C21D8(ctx, base);
  REX_STORE_U32(mgr + 35180, 0);
  REX_STORE_U32(mgr + 35176, color);
}
#endif
