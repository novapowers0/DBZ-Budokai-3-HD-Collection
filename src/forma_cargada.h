// dbz3 - "la forma f del luchador x ya esta leida entera", con la comprobacion del propio juego.
//
// sub_82109260(x, forma): 0 = queda algo por leer; mira los nodos de cuerpo y fichero del modelo y el del moveset
// (los tres en estado 3). modelo+36 a 0 solo dice que el modelo NO se ha procesado todavia, no que se haya leido:
// procesarlo antes (sub_821370B8) lee la cabecera de un bufer a medias y el juego se cierra (0xC0000005, 22/12).
#pragma once
#include "generated/dbz3_init.h"
#include "region.h"

REX_EXTERN(sub_82109260);
DBZ3_EXTERN_EU(dbz3eu_sub_82109360);

namespace dbz3 {
inline bool FormaCargada(const PPCContext& ctx, uint8_t* base, uint32_t x, uint32_t forma) {
  PPCContext c = ctx;
  c.r3.u64 = x;
  c.r4.u64 = forma;
  DBZ3_CALL2(sub_82109260, dbz3eu_sub_82109360)(c, base);
  return c.r3.u32 != 0;
}
}  // namespace dbz3
