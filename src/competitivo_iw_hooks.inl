// SPDX-License-Identifier: MIT
// Solo se compila en combate.cpp. Direcciones del motor HD US; las parejas de IW son SLES-553.47.
#include "competitivo_iw_guardia.h"

bool dbz3::combate::EscudoIW(uint8_t* base, uint32_t x) {
  return CompHumano(base, x) && iw::Guardia() && !REX_LOAD_U8(x + 8211) &&
         iw::Escudo(CompEstado(base, x), REX_LOAD_U16(x + kAct), CompG(base, x));
}

dbz3::comp::aura::Estado dbz3::comp::aura::Leer(uint8_t* base, uint32_t lado) {
  using namespace dbz3::combate;
  if (!base || lado > 1 || !Competitivo() || BattleState(base) != 4) return {};
  const uint32_t x = Fighter(base, int(lado));
  return {Burst(base, x), EscudoIW(base, x)};
}

namespace dbz3::combate {
namespace {
// Dentro de 8210C700 el movimiento ya ha actualizado la animacion y el cobro.
// Cancelar solo un golpe conectado. El bit 4 es el que comprueba 820F7678.
bool CompCancelar(PPCContext& ctx, uint8_t* base, uint32_t x) {
  if (ctx.lr != 0x8210CC80 || !CompAvance(base, x) || REX_LOAD_U16(x + kAct) != 15) return false;
  const uint32_t nodo = REX_LOAD_U32(x + 6048), indice = REX_LOAD_U32(x + 5980);
  if (!nodo || indice >= 32 || (REX_LOAD_U32(nodo + 8) & (0x400 | 8 | 4)) ||
      !(REX_LOAD_U32(x + 4960 + 504 + 16 * indice) & 4)) return false;
  PPCContext llamada = ctx;
  if (!Burst(base, x)) {
    // Adaptacion HD fuera del Burn: tarifa de la esquiva corta. Comprobar antes de cancelar.
    llamada.r5.u64 = 2;
    llamada.f1.f64 = iw::kCosteCancelar;
    __imp__sub_82115518(llamada, base);
    if (!llamada.r3.u32) return false;
    llamada = ctx;
    llamada.r5.u64 = 0;
    llamada.f1.f64 = iw::kCosteCancelar;
    __imp__sub_82115518(llamada, base);
  }
  CompCambiar(base, x, iw::kDash | iw::kGratis, 0);
  REX_STORE_U32(x + 6248, 1);
  llamada = ctx;
  sub_82114428(llamada, base);
  REX_STORE_U16(x + 3252, 0);
  llamada.r3.u64 = x;
  llamada.r4.u64 = iw::kAvance;
  sub_82103908(llamada, base);
  llamada.r3.u64 = x + 4960;
  sub_820F6560(llamada, base);
  llamada.r3.u64 = x;
  llamada.r4.s64 = -2;
  sub_82112E50(llamada, base);
  return true;
}
}  // namespace
}  // namespace dbz3::combate

// Los dos gatillos izquierdos son entradas independientes en IW (202A00), no atajos P+G o P+K+G+E.
// Este lector hoja consulta los contadores de ambos bancos del pad. Filtrar el mapa durante la lectura
// conserva sus flancos, los contadores de botones reales y la asignacion del usuario fuera del combate.
REX_HOOK_RAW(sub_820F6770) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32 - 4960;
  if (!CompHumano(base, x)) return __imp__sub_820F6770(ctx, base);
  const uint32_t cfg = Mgr(base) + (REX_LOAD_U16(x + kPadIdx) + 4382u) * 8;
  const uint8_t lt = REX_LOAD_U8(cfg), lb = REX_LOAD_U8(cfg + 2), rb = REX_LOAD_U8(cfg + 3);
  // Solo se retira el gatillo cuyo bloque esta activo: en manual, el otro conserva su atajo de B3.
  if (iw::L2()) REX_STORE_U8(cfg, 0);
  if (iw::L1() || iw::Guardia()) REX_STORE_U8(cfg + 2, 0);
  if (CompR1(CompEstado(base, x))) REX_STORE_U8(cfg + 3, 0);
  __imp__sub_820F6770(ctx, base);
  REX_STORE_U8(cfg, lt);
  REX_STORE_U8(cfg + 2, lb);
  REX_STORE_U8(cfg + 3, rb);
  if (iw::Guardia() && REX_LOAD_U16(x + kAct) == 1) CompGuardia(base, x, true);
}

// B3 1AB650: solo decide si se pulso la entrada. 820F7BB0 aun recorre los nodos por prioridad,
// comprueba la ventana, 820F7588 (forma/capsula/ki) y 820F7758 (estado). No simular P/K/G:
// si la forma o la definitiva no son legales, E queda disponible para su entrada normal. No usar
// la lista de definitivas vistas en cuadros anteriores: puede pertenecer al futuro de un rollback.
REX_HOOK_RAW(sub_820F79C8) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32 - 4960, node = ctx.r4.u32;
  if (node && (ctx.lr == 0x820F8210 || ctx.lr == 0x820F7E24) && CompHumano(base, x)) {
    const uint16_t botones = REX_LOAD_U16(node + 2), condicion = REX_LOAD_U16(node + 10);
    const uint32_t s = CompEstado(base, x);
    if (botones == 15 && (condicion & 0x400) && iw::L2()) {   // sin L2, P+K+G+E llega al Hiper de B3
      ctx.r3.u64 = (s & iw::kActiva) != 0;
      return;
    }
    if (botones == 15 && (condicion & 8) && (REX_LOAD_U16(node + 12) & 0x8000) && iw::Definitiva()) {
      ctx.r3.u64 = (s & iw::kUltima) != 0;
      return;
    }
    if (botones == 7 && (condicion & 0x407) == 4 && iw::Forma()) {
      ctx.r3.u64 = (s & iw::kForma) != 0;
      return;
    }
  }
  __imp__sub_820F79C8(ctx, base);
}

// 223AE0: el selector comprueba por si mismo que falta ki y hay control. Accion 4 conserva
// entrada, carga progresiva, limites de forma y salida nativos. Prioridad de la guardia ya iniciada.
REX_HOOK_RAW(sub_821032F0) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32 - 4960;
  if (ctx.lr != 0x8210A968 || !CompHumano(base, x) || !iw::L1()) return __imp__sub_821032F0(ctx, base);
  ctx.r3.u64 = iw::Carga(CompEstado(base, x), CompG(base, x));
}

// 2111F0 / 223AE0: el motor HD concede la guardia con sus vetos de orientacion y control.
// R1 usa el sprint frontal del motor. El selector tambien se consulta durante un impacto.
REX_HOOK_RAW(sub_8210A8C0) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32;
  const bool impacto = ctx.lr == 0x8210F090;
  if (impacto && EscudoIW(base, x)) { ctx.r3.u64 = 1; return; }
  __imp__sub_8210A8C0(ctx, base);
  if (!CompHumano(base, x)) return;
  if (!impacto && ctx.r3.u32 <= 3 && CompAvance(base, x)) {
    ctx.r3.u64 = iw::kAvance;
    CompCambiar(base, x, iw::kDash, 0);
  }
  if (iw::Guardia()) CompGuardia(base, x, ctx.r3.u32 == 1);
}

// No transformar la guardia en esquiva por la ventana de los primeros diez cuadros de G.
REX_HOOK_RAW(sub_82117B50) {
  if (ctx.lr == 0x8210F134 && dbz3::combate::EscudoIW(base, ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82117B50(ctx, base);
}

// La colision ya consumio el proyectil. Devolver el resultado nativo "sin reaccion"
// evita el dano (8211BE30/BED0), el cambio a 26 y la limpieza del combo en 8210EC18.
REX_HOOK_RAW(sub_8211BA50) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32;
  if (ctx.lr != 0x8210EC08 || !EscudoIW(base, x)) return __imp__sub_8211BA50(ctx, base);
  PPCContext destello = ctx;
  destello.r4.u64 = 1;
  sub_82119928(destello, base);
  ctx.r3.s64 = -1;
}

// 215AC0: contraataque antes del cuadro 10 si la direccion guardada al aceptar fue positiva.
// B3 vuelve a mirar la duracion de G en 8210DB54. Darle el resultado guardado solo durante
// el tick de la accion 39; el siguiente comando tiene que ver el contador de G real.
REX_HOOK_RAW(sub_8210D9E8) {
  using namespace dbz3::combate;
  const uint32_t x = ctx.r3.u32;
  if (!CompHumano(base, x) || !iw::Defensa() || !(CompEstado(base, x) & iw::kTeleport))
    return __imp__sub_8210D9E8(ctx, base);
  const uint32_t g = REX_LOAD_U32(x + kTimers + 8);
  const bool contra = (CompEstado(base, x) & iw::kContra) && LoadF(base, x + 3256) < 10.0f;
  REX_STORE_U32(x + kTimers + 8, contra ? 1u : 100u);
  __imp__sub_8210D9E8(ctx, base);
  REX_STORE_U32(x + kTimers + 8, g);
}
