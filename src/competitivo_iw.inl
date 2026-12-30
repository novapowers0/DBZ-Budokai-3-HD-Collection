// SPDX-License-Identifier: MIT
// Incluido dentro del espacio privado de combate.cpp, tras Competitivo().
uint32_t CompEstado(uint8_t* base, uint32_t x) {
  return iw::Decodificar(REX_LOAD_U32(x + iw::kEstado));
}
void CompCambiar(uint8_t* base, uint32_t x, uint32_t quitar, uint32_t poner) {
  // Si el jugador acaba de activar el ajuste en pleno Hiper, dejar que B3 lo termine.
  if (REX_LOAD_U8(x + kHyper)) return;
  const uint32_t antes = CompEstado(base, x), despues = (antes & ~quitar) | poner;
  if (antes != despues) REX_STORE_U32(x + iw::kEstado, iw::Codificar(despues));
}
bool CompHumano(uint8_t* base, uint32_t x) {
  return Competitivo() && BattleState(base) == 4 && SideOf(base, x) >= 0 &&
         !REX_LOAD_U8(x + kHyper) && PadRecord(base, x) >= 0;
}
bool CompG(uint8_t* base, uint32_t x) {
  return int32_t(REX_LOAD_U32(x + kTimers + 8)) > 0;
}
// La guardia puede mantenerse sin volver a pasar por el selector de accion.
// Comprobar el presupuesto al leer G y al aceptar la guardia, sin cobrar dos veces.
bool CompGuardia(uint8_t* base, uint32_t x, bool enGuardia) {
  const uint32_t s = CompEstado(base, x);
  const bool g = enGuardia && CompG(base, x) && !REX_LOAD_U8(x + 8211);
  const bool suficiente = LoadF(base, x + 6720) > 0 || LoadF(base, x + kKi) >= iw::kCosteEscudo;
  const uint32_t nuevo = iw::ConGuardia(s, g, suficiente);
  CompCambiar(base, x, iw::kBits, nuevo);
  return (nuevo & iw::kGuardia) != 0;
}

bool CompR1(uint32_t s) {
  // Respetar la asignacion local de RB para cancelar fuera de Burn.
  return iw::L2() && ((s & iw::kBurst) || dbz3::net::Session::Get().active() || CancelButton() != 0x0800);
}
bool CompAvance(uint8_t* base, uint32_t x) {
  if (!CompHumano(base, x)) return false;
  const uint32_t s = CompEstado(base, x);
  return CompR1(s) && iw::Avance(s, REX_LOAD_U16(x + kAct), CompG(base, x),
      REX_LOAD_U8(x + kHyperState) != 2 || REX_LOAD_U8(x + 8211) || REX_LOAD_U8(x + 8207) ||
      REX_LOAD_U16(Mgr(base) + 35204) || REX_LOAD_U8(Mgr(base) + 35570));
}
void CompMando(uint8_t* base, uint32_t user) {
  if (!Competitivo()) return;
  const uint32_t r = kPads + 184 * user;
  for (int lado = 0; lado < 2; ++lado) {
    const uint32_t x = Fighter(base, lado);
    if (!x || PadRecord(base, x) != int(user)) continue;
    const uint32_t cfg = Mgr(base) + (REX_LOAD_U16(x + kPadIdx) + 4382u) * 8;
    const uint32_t antes = CompEstado(base, x);
    const bool dash = CompR1(antes);
    uint16_t e = 0;
    for (uint32_t j = 0; j < 8; ++j) {
      if ((j == 0 && iw::L2()) || (j == 2 && (iw::L1() || iw::Guardia())) || (j == 3 && dash)) continue;
      if (REX_LOAD_U8(cfg + j) == 8) e |= uint16_t(0x100u << j);
    }
    const uint16_t nuevo = REX_LOAD_U16(r + 14);
    uint32_t p = iw::Entrada(REX_LOAD_U16(r + 12), iw::L2() ? nuevo : uint16_t(nuevo & ~0x0100),
                             REX_LOAD_U16(r + 108), e);
    if (!dash) p &= ~iw::kDash;
    // IW 22AAE0: rechazar en el flanco, incluso si B3 descarta el nodo antes de evaluarlo.
    if ((p & iw::kActiva) && !(antes & iw::kBurst) && BattleState(base) == 4 && !REX_LOAD_U8(x + kHyper)) {
      const float ki = LoadF(base, x + kKi);
      if (!iw::PuedeActivar(antes, ki, LoadF(base, x + 6720) > 0)) {
        p &= ~iw::kActiva;
        REXLOG_INFO("dbz3 combate: COMP L2 del lado {} con ki {:.0f}: sin una barra", lado + 1, ki);
      }
    }
    uint32_t s = iw::ConEntrada(antes, p);
    if (REX_LOAD_U16(x + kAct) != 1 || !iw::Guardia()) s &= ~iw::kGuardia;
    if (REX_LOAD_U16(x + kAct) != 39) s &= ~(iw::kTeleport | iw::kContra);
    CompCambiar(base, x, iw::kBits, s);
    // No borrar el boton del registro:
    // sub_8208FD58 necesita su valor anterior para no repetir el flanco al mantener L1 o L2.
  }
}

// 2318B0. No falsificar +2762: el motor intentaria quitar una pista de armadura
// inexistente (8211B94C). Resolver solo contactos reales, nunca la ruta de agarre.
bool CompAbsorber(PPCContext& ctx, uint8_t* base, uint32_t x, uint32_t atacante, uint32_t hr) {
  if (!Competitivo() || BattleState(base) != 4 || !hr || REX_LOAD_U16(x + kHitPending) != 1 ||
      REX_LOAD_U8(x + kHyper)) return false;
  const uint32_t s = CompEstado(base, x);
  const uint16_t accion = REX_LOAD_U16(x + kAct), flags = REX_LOAD_U16(x + kHitProps);
  const bool escudo = EscudoIW(base, x);
  if (!escudo && !iw::Armadura(s, accion, 1, flags)) return false;
  PPCContext prueba = ctx;
  prueba.r3.u64 = REX_LOAD_U32(x + 6060);
  prueba.f1.f64 = LoadF(base, 0x8201FBB0);  // mismo angulo que 8211B910
  sub_82110D78(prueba, base);
  if (!escudo && prueba.r3.u32) return false;
  if (escudo) {
    // Dejar el contacto normal a la rama 4 de HD con sus chispas y sonido.
    // Los rompeguardias y los golpes traseros pueden elegir otra fila del HR.
    const uint32_t fila = REX_LOAD_U8(0x8201F22C + accion);
    if (!prueba.r3.u32 && fila < 8 && REX_LOAD_U16(hr + 16 * fila + 4) == 4 &&
        !(flags & 0x20) && !REX_LOAD_U8(atacante + 8193) && !(REX_LOAD_U16(x + 2788) & 0x40) &&
        !REX_LOAD_U8(x + 2765)) return false;
  } else {
    REX_STORE_U8(x + 8199, 1);
  }
  REX_STORE_U16(x + kHitPending, 0);
  REX_STORE_U16(x + kHitProps, 0);
  REX_STORE_U32(x + kHitFrom, 0);
  REX_STORE_U8(x + 8200, 0);
  prueba = ctx;
  prueba.r4.u64 = 1;
  sub_82119928(prueba, base);  // destello de absorcion de la colision HD
  return true;
}
