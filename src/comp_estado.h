// SPDX-License-Identifier: MIT
// R16 COMP: lectura del estado publicado por combate.cpp; lados 0 y 1.
#pragma once
#include <cstdint>

namespace dbz3::comp {
// Solo true cuando las reglas competitivas estan activas y el luchador esta en Aura Burst.
// Lectura desde cualquier hilo (copia atomica; nunca escribe el estado Hiper de B3).
bool EnBurst(int lado);
// Ki actual en bloques de 1000, limitado a [0, 6]. Lado invalido o sin combate = 0.
float KiBloques(int lado);
}  // namespace dbz3::comp

namespace dbz3::combate::iw {
// Unicamente el campo de ki guardado del Hiper, dentro del snapshot del luchador. El motor lo
// inicializa al comenzar el asalto. Conservar la firma anterior y no fabricar una direccion de heap.
constexpr uint32_t kEstado = 6116, kFirma = 0x434D5000, kBits = 0xfff;
constexpr uint32_t kBurst = 1, kGratis = 2, kMantiene = 4, kPersigue = 8, kActiva = 16,
                   kUltima = 32, kForma = 64, kAgotada = 128, kGuardia = 256,
                   kTeleport = 512, kContra = 1024, kDash = 2048;
constexpr uint32_t kEntrada = kMantiene | kPersigue | kActiva | kUltima | kForma | kDash;
constexpr uint32_t Decodificar(uint32_t v) { return (v & ~kBits) == kFirma ? v & kBits : 0; }
constexpr uint32_t Codificar(uint32_t s) { return s ? kFirma | (s & kBits) : 0; }

// PAD PS2: SLES 0x47D410[0]=0x20 (L2), [2]=0x10 (L1), [5]=8 (E). Para E se usa el
// mapa de B3 del usuario. La pulsacion nueva es la del registro sincronizado, nunca la del host.
constexpr uint32_t Entrada(uint16_t mantenido, uint16_t nuevo, uint16_t dir, uint16_t e) {
  uint32_t p = (mantenido & 0x0400) ? kMantiene : 0;
  if (nuevo & 0x0400) p |= kPersigue;
  if (nuevo & 0x0100) return p | kActiva;
  if (nuevo & 0x0800) p |= kDash;  // R1, funcion 0x40 en IW
  if (nuevo & e) {
    if ((dir & 0x50) == 0x10) p |= kUltima;
    if ((dir & 0x50) == 0x40) p |= kForma;
  }
  return p;
}
constexpr uint32_t ConEntrada(uint32_t s, uint32_t p) {
  return (s & ~(kEntrada | ((p & kMantiene) ? 0u : kGuardia | kAgotada))) | p;
}
// IW 0x2238E0; se comprueban P, K y E aparte. No tomar abs(int16_min).
constexpr unsigned Teleport(int g, int dir, int t) {
  return !g || g < -5 || g > 10 || t <= -16 || t >= 16 ? 0 : dir < 0 ? 1 : dir > 0 ? 2 : 0;
}
static_assert(Entrada(0x0500, 0x2500, 0x10, 0x2000) == (kMantiene | kPersigue | kActiva));
static_assert(Entrada(0, 0x2000, 0x50, 0x2000) == 0 && Entrada(0, 0, 0x40, 0x2000) == 0);
static_assert(Entrada(0, 0x8000, 0x40, 0x8000) == kForma && Entrada(0, 0x8000, 0x10, 0x8000) == kUltima);
static_assert(ConEntrada(Decodificar(Codificar(kGratis | kGuardia | kAgotada | kActiva)), 0) == kGratis);
static_assert(Decodificar(0x447A0000) == 0 && Decodificar(0xbf800000) == 0);
static_assert(Teleport(-5, -1, 15) == 1 && Teleport(10, 1, -15) == 2 && !Teleport(0, 1, 5) && !Teleport(1, 1, 16));

constexpr float kUmbral = 1000.0f, kFin = 20.0f, kDrenaje = 10.0f, kCosteEscudo = 15.0f;
constexpr float kCosteCancelar = 300.0f;
constexpr int kMejora = 5;
constexpr uint16_t kAvance = 9;  // inicio del sprint frontal de B3, suelo y aire

constexpr bool PuedeActivar(uint32_t s, float ki, bool ilimitado) {
  return !(s & kBurst) && (ilimitado || ki >= kUmbral);
}
constexpr bool Termina(float ki, float maximo, bool ilimitado) {
  return (ilimitado ? maximo : ki) < kFin;
}
constexpr bool Carga(uint32_t s, bool g) {
  return (s & kMantiene) && !(s & kBurst) && !g;
}
// 2111F0: sin ki se bloquea el escudo hasta soltar L1. En Burn no hay cuota.
constexpr uint32_t ConGuardia(uint32_t s, bool g, bool suficiente) {
  s &= ~kGuardia;
  if (!g || !(s & kMantiene) || (s & kAgotada)) return s;
  return s | ((s & kBurst) || suficiente ? kGuardia : kAgotada);
}
constexpr bool Escudo(uint32_t s, unsigned accion, bool g) {
  return g && accion == 1 && (s & (kMantiene | kGuardia | kAgotada)) == (kMantiene | kGuardia);
}
constexpr bool Perseguir(uint32_t s, bool disponible, unsigned seguidas, bool agotado, bool g) {
  return (s & kPersigue) && disponible && seguidas < 3 && !agotado && !g;
}
constexpr bool Avance(uint32_t s, unsigned accion, bool g, bool bloqueado) {
  return (s & kDash) && !(s & (kMantiene | kActiva)) && !g && !bloqueado &&
         (accion <= 3 || accion == 15);
}
constexpr bool Armadura(uint32_t s, unsigned accion, unsigned tipo, unsigned flags) {
  // 2318B0: el golpe fuerte (0x20) atraviesa la armadura. Tipo HD 2 = agarre.
  return (s & kBurst) && accion == kAvance && tipo == 1 && !(flags & 0x20);
}
constexpr bool Gratuito(uint32_t flags, uint64_t retorno, bool persigue) {
  // Comprobacion y pago: solo los sitios del motor que implementan estas acciones.
  if (persigue && ((flags == 10 && retorno == 0x8210B2B0) ||
                   (flags == 0 && retorno == 0x8210B42C))) return true;
  if (flags == 10) return retorno == 0x82117CB8 || retorno == 0x82117BE0;
  return flags == 8 && (retorno == 0x8210EB64 || retorno == 0x8210EE7C || retorno == 0x8210F2D8);
}
constexpr bool Especial(uint32_t condiciones) {
  return (condiciones & 0x30000) && !(condiciones & 8);
}
}  // namespace dbz3::combate::iw
