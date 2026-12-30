// Pantalla de resultados, batalla y mapas. La logica de calculo sigue en el guest.
DBZ3_HOOK(sub_8215AE58, dbz3eu_sub_8215AE18) {
  dbz3::ficha98::LecturaDU lectura(base);  // experiencia hasta el siguiente nivel
  orig(ctx,base);
}
DBZ3_HOOK(sub_8215ECE0, dbz3eu_sub_8215ECA0) {
  dbz3::ficha98::LecturaDU lectura(base);  // limite de nivel
  orig(ctx,base);
}
DBZ3_HOOK(sub_821C0D10, dbz3eu_sub_821BFAF8) {
  dbz3::ficha98::LecturaDU lectura(base);
  orig(ctx,base);
}
DBZ3_HOOK(sub_821C1C80, dbz3eu_sub_821C0A68) {
  dbz3::ficha98::LecturaDU lectura(base);  // requisitos de nivel de las marcas
  orig(ctx,base);
}
// Los cuatro consumidores de CC4F0 escriben el registro devuelto en su anfitrion.
// Entregarles la fila original tras recoger la nueva. Resto de campos intactos.
DBZ3_HOOK(sub_821CC4F0, dbz3eu_sub_821CB2D8) {
  using namespace dbz3::ficha98;
  const auto dst=ctx.r3.u32;
  orig(ctx,base);
  if (!dst || !panel || base[dst+1]!=casPanel) return;
  const int modo=REX_LOAD_U8(dbz3::GA(0x824BA110)+1);
  Fila propia{}, nativa{};
  std::memcpy(propia.data(),base+dst+4,12);
  if (modo==6 && casArena==casPanel) {
    std::memcpy(nativa.data(),base+arena+600+12*casPanel,12);
    if (Valida(propia)) std::memcpy(base+arena+4420,propia.data(),12);
  } else if (modo==1 && casPanel==Casilla(base)) {
    nativa=LeerDU(Bloque(base,casPanel));
  } else return;
  std::memcpy(base+dst+4,nativa.data(),12);
  Confirmar(panel,propia);
}
DBZ3_HOOK(sub_821CC358, dbz3eu_sub_821CB140) {
  using namespace dbz3::ficha98;
  Ocultar();
  panel={};
  casPanel=-1;
  orig(ctx,base);
}
// Arena: el selector normal prepara 4420 desde 600 + 12 * alias. La vuelta
// para otra pelea vuelve a copiar esa fila aun sin pasar por la rueda.
DBZ3_HOOK(sub_82179340, dbz3eu_sub_821792F8) {
  using namespace dbz3::ficha98;
  const auto buf=ctx.r3.u32;
  const int slot=int(int16_t(ctx.r4.u32));
  orig(ctx,base);
  if (buf==arena && jugadorArena && slot==casArena && REX_LOAD_U8(dbz3::GA(0x824BA110)+1)==6)
    std::memcpy(base+arena+4420,Datos(jugadorArena).data(),12);
}
DBZ3_HOOK(sub_82179608, dbz3eu_sub_821795C0) {
  using namespace dbz3::ficha98;
  const auto buf=ctx.r3.u32;
  const int lado=int(uint8_t(ctx.r4.u32));
  if (REX_LOAD_U8(dbz3::GA(0x824BA110)+1)!=6 || !buf || lado>1) return orig(ctx,base);
  const int slot=base[buf+4416];
  if (slot>=38) return orig(ctx,base);
  // 82179608 usa la misma tabla casilla->ID que ha preparado select_ext.
  const int id=REX_LOAD_U16(dbz3::GA(0x82020618)+2*slot);
  const bool repite=ctx.lr==dbz3::GuestAddr(0x8216E0CCu,0x8216E034u);
  auto q=repite && slot==casArena ? jugadorArena : Identidad(id);
  if (lado==0 && buf==arena) {
    jugadorArena=q;
    casArena=slot;
  }
  if (q) {
    std::memcpy(base+buf+4420,Datos(q).data(),12);
    REXLOG_INFO("dbz3 fichas Z: Arena lado {} {} alias {} nivel {}",lado,q.clave,slot,int(base[buf+4420]));
  }
  orig(ctx,base);
  if (q && repite) REX_STORE_U16(dbz3::GA(0x8245EFC0)+32+80*lado,uint16_t(q.plaza));
}
// El reinicio de partida puede ocurrir sin cerrar el ejecutable.
DBZ3_HOOK(sub_821D2958, dbz3eu_sub_821D1740) {
  const bool reinicio=ctx.r3.u32==dbz3::GA(0x824BA110);
  orig(ctx,base);
  if (reinicio) dbz3::ficha98::Limpiar();
}
// D3310 ya ha puesto fecha, aleatorios y contador definitivos antes del #SPF.
// Cada revision conserva su copia: restaurar una partida recupera ese estado.
DBZ3_HOOK(sub_821D3310, dbz3eu_sub_821D20F8) {
  using namespace dbz3::ficha98;
  const auto buf=ctx.r3.u32;
  orig(ctx,base);
  if (!buf || bloqueada) return;
  const auto p=Marca(base+buf+48);
  if (!Identificada(p) || (Identificada(partida) &&
      !std::equal(p.begin(),p.begin()+16,partida.begin()))) return;
  if (carpeta.empty()) carpeta=Perfil();
  if (carpeta.empty() || carpeta!=Perfil()) return;
  partida=p;
  pendiente=pendiente || !filas.empty();
  Escribir();
}
