// SPDX-License-Identifier: MIT
// En la composición local de B3, sin escribir en el ACM ni en la pose que recibe el siguiente paso.
namespace pose_trunks20 {
struct Paso { unsigned codigo, primero, ultimo; };
struct Cuadro { uint16_t giro[6][3]; };
#include "trunks20_claves.inl"
constexpr std::string_view canales[] = {"CHEST","LARMROT","LARM2","RARMROT","RARM2","NECK"};
constexpr const Paso* Buscar(unsigned codigo, float tiempo) {
  for (const auto& p : pasos)
    if (codigo == p.codigo && tiempo > 0 && tiempo < p.ultimo) return &p;
  return nullptr;
}
inline bool Componer(PPCContext& ctx, uint8_t* base, Dbz3GuestFn orig) {
  using dbz3::another_road::trunks20::ActorEnDuelo;
  if (!dbz3::another_road::b3::CombateEnCurso() || dbz3::net::Session::Get().active()) return false;
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) return false;
  const uint32_t x = ctx.r30.u32 - 0x650, mod = ctx.r3.u32;
  const int lado = x == mgr + 2096 ? 0 : x == mgr + 2096 + 8240 ? 1 : -1;
  if (lado < 0 || !ActorEnDuelo(lado) || REX_LOAD_U32(x + 7420) != 8 || REX_LOAD_U32(x + 2980) > 1 ||
      mod < 0x10000000u || mod >= 0xeffff000u || REX_LOAD_U32(x + 0x650 + 0x538) != mod) return false;
  const float tiempo = std::bit_cast<float>(uint32_t(REX_LOAD_U32(x + 3160)));
  const Paso* paso = Buscar(REX_LOAD_U32(x + 2928), tiempo);
  if (!paso) return false;
  const uint32_t n = REX_LOAD_U32(mod + 1048), plano = REX_LOAD_U32(mod + 1068), acm = REX_LOAD_U32(mod + 1132);
  if (!n || n > 128 || plano < 0x10000000u || plano > 0xefffe000u ||
      acm < 0x10000000u || acm > 0xeffff000u || (REX_LOAD_U32(acm) & 0xFFFFFF) != 0x41434D) return false;
  const uint32_t nb = REX_LOAD_U32(acm + 24), p = REX_LOAD_U32(acm + 28);
  const uint32_t nombres = p && p < 0x10000000u ? acm+p : p;
  if (nb != 44 || nombres < 0x10000000u || nombres > 0xeffff000u) return false;
  int indice[6] = {-1,-1,-1,-1,-1,-1};
  for (unsigned j = 0; j < n; ++j) {
    const unsigned i = REX_LOAD_U16(mod + 1200 + 2*j);
    if (i >= nb) continue;
    const auto suf = pose_nave::Sufijo(REX_RAW_ADDR(nombres + 32*i));
    for (int k = 0; k < 6; ++k) if (suf == canales[k]) {
      if (indice[k] >= 0) return false;
      indice[k] = int(j);
    }
  }
  for (int j : indice) if (j < 0) return false;
  static thread_local uint32_t copia = 0;
  if (!copia) copia = rex::system::kernel_state()->memory()->SystemHeapAlloc(128*64 + 64,32);
  if (!copia) return false;
  std::memcpy(REX_RAW_ADDR(copia),REX_RAW_ADDR(plano),n*64);
  const unsigned t = unsigned(tiempo), aux = copia + 128*64;
  PPCContext c = ctx;
  for (int k = 0; k < 6; ++k) {
    const uint32_t dst = copia + 64*indice[k];
    auto rotar = [&](uint32_t destino, unsigned f) {
      const auto& g = cuadros[paso->primero + f].giro[k];
      c.r3.u64=destino; c.r4.u64=g[0]; c.r5.u64=g[1]; c.r6.u64=g[2];
      DBZ3_CALL2(sub_82090C98, dbz3eu_sub_82090C08)(c,base);
    };
    rotar(dst,t);
    if (tiempo > t) {
      rotar(aux,t+1);
      c.r3.u64=dst; c.r4.u64=dst; c.r5.u64=aux; c.f1.f64=tiempo-t;
      DBZ3_CALL2(sub_82091088, dbz3eu_sub_82090FF8)(c,base);
    }
  }
  struct Restaurar {
    volatile uint32_t* puntero;
    uint32_t plano;
    ~Restaurar() { *puntero = __builtin_bswap32(plano); }
  } r{reinterpret_cast<volatile uint32_t*>(REX_RAW_ADDR(mod+1068)),plano};
  static thread_local unsigned vistos = 0;
  const unsigned bit = 1u << (unsigned(paso - pasos) + 7u * unsigned(lado));
  if (!(vistos & bit)) {
    vistos |= bit;
    REXLOG_INFO("dbz3 AR: Trunks lado={} codigo={:X} cuadro={} canales=6", lado, paso->codigo, tiempo);
  }
  *r.puntero = __builtin_bswap32(copia);
  orig(ctx,base);
  return true;
}
}  // namespace pose_trunks20