// dbz3 - MX1 (25/12/2026): modelos con mas huesos que los del juego. US y EU (src/eu_map.h).
//
// El juego reserva la memoria del modelo de un luchador ANTES de leer su archivo, contando con 128 huesos
// (sub_82134640), y la de cada pieza de cara o boca con 16 (sub_82136D28); al montarlo (sub_821349F0 y
// sub_821370B8) no comprueba nada, y un modelo con mas huesos escribe encima de la memoria de otros. La paleta
// de huesos de cada dibujo (sub_820AA0F8) tiene sitio para 128 entradas de 48 B, tambien sin comprobar.
// Con dbz3_modelo_grande:
//  - la instancia (matrices) que no cabe se pide aparte, a su medida: sub_8208DDF0 ya lo hace sola si r5 = 0, y
//    es lo que usa el juego en las pantallas. Se suelta con el modelo. La que cabe sigue igual, byte a byte.
//  - la paleta pasa a 256 entradas, el maximo del formato (el vertice guarda su hueso en un byte).
//  - si se acaban los 150 MB que el juego reserva al arrancar para todo, lo que no cabe se pide aparte en vez de
//    dar 0 (que casi nadie mira). Mientras quepa, todo sigue en su sitio de siempre.
// Un modelo de mas de 255 huesos no se puede montar: ports_guard.cpp lo cambia por uno bueno y avisa.
// Informe y topes: docs/03_formatos/MODELOS_GRANDES.md.
#include "modelo_grande.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"

REXCVAR_DEFINE_BOOL(dbz3_modelo_grande, true, "DBZ3/Mods", "Admite modelos de luchador de hasta 255 huesos");

// Parejas EU medidas con tools/eu_map.py (alineadas, sin diferencias).
DBZ3_EXTERN_EU(dbz3eu_sub_820A2C00);
DBZ3_EXTERN_EU(dbz3eu_sub_822F4DD8);
DBZ3_EXTERN_EU(dbz3eu_sub_822F4D48);

namespace {
constexpr uint32_t kPer = 144, kCara = 176;   // lo que ocupa el luchador / la cara antes de su memoria fija
// La memoria fija son dos trozos seguidos: el objeto, (n + 1) * 8 B redondeado a 16, y la instancia.
constexpr uint32_t Objeto(uint32_t n) { return ((n + 1) * 8 + 15) & ~15u; }

bool Sonda() {
  static const bool s = std::getenv("DBZ3_SONDA_MODELO") != nullptr;
  return s;
}
// Monton del juego (sub_82089F58): bloques, los de clase 0, bytes EN USO y tamano. Iguales en US y EU (tools/eu_map.py).
constexpr uint32_t kBloques = 0x8238A6F0, kBloques0 = 0x8238A6F4, kEnUso = 0x8238A6F8, kMonton = 0x8238A700;
std::unordered_map<uint32_t, uint32_t> g_fuera;   // bloque pedido aparte -> lo que dio malloc
void Anota(uint8_t* base, const char* que, uint32_t modelo, uint32_t huesos) {
  if (!Sonda()) return;
  REXLOG_INFO("sonda modelo: {} {:08X} huesos {} monton {} B de {} en {} bloques", que, modelo, huesos,
              REX_LOAD_U32(kEnUso), REX_LOAD_U32(kMonton), REX_LOAD_U32(kBloques));
}
// Suelta la instancia pedida aparte. `uso` = cuenta de usos: con 1, orig libera el bloque del modelo.
void Suelta(PPCContext& ctx, uint8_t* base, Dbz3GuestFn orig, uint32_t uso, uint32_t inst, uint32_t fija) {
  const uint32_t m = ctx.r3.u32;
  const uint32_t aparte = m && REX_LOAD_U32(m + uso) == 1 && REX_LOAD_U32(m + inst) != m + fija
                              ? REX_LOAD_U32(m + inst) : 0;
  orig(ctx, base);
  if (aparte) {
    PPCContext c = ctx;
    c.r3.u64 = aparte;
    DBZ3_CALL_EU(sub_82089C10)(c, base);
  }
  if (m) Anota(base, aparte ? "suelta grande" : "suelta", m, 0);
}
}  // namespace

namespace dbz3::modelo_grande {
bool Imposible(uint8_t* base, uint32_t amb) {   // amb ya preparado: tabla de hijos con punteros
  const uint32_t awo = REX_LOAD_U32(REX_LOAD_U32(amb + 20)), n = awo ? REX_LOAD_U32(awo + 16) : 0;
  const bool no = n > (REXCVAR_GET(dbz3_modelo_grande) ? 255u : 128u);
  if (no) REXLOG_ERROR("dbz3 modelo grande: el modelo {:08X} tiene {} huesos y no se puede montar", amb, n);
  return no;
}
}  // namespace dbz3::modelo_grande

DBZ3_HOOK(sub_8208DDF0, dbz3eu_sub_8208DDB8) {   // r3 = objeto, r4 = opciones, r5 = memoria para la instancia (0 = pedirla)
  const uint32_t obj = ctx.r3.u32, fija = ctx.r5.u32, n = obj ? REX_LOAD_U32(obj + 4) : 0;
  // Solo el luchador (128) y la cara (16) pasan memoria fija, pegada al objeto: asi se reconocen.
  const uint32_t caben = fija == obj + Objeto(128) ? 128 : fija == obj + Objeto(16) ? 16 : 0;
  // El objeto (8 B por hueso) invade la instancia fija, que ya no se usa y es mucho mayor.
  const bool grande = obj && caben && n > caben && REXCVAR_GET(dbz3_modelo_grande);
  if (grande) ctx.r5.u64 = 0;
  orig(ctx, base);
  if (grande) REXLOG_INFO("dbz3 modelo grande: {} huesos (caben {}): memoria propia {:08X}", n, caben, ctx.r3.u32);
  if (caben) Anota(base, grande ? "monta grande" : "monta", obj - (caben == 128 ? kPer : kCara), n);
}

DBZ3_HOOK(sub_82134860, dbz3eu_sub_82134968) { Suelta(ctx, base, orig, 124, 76, kPer + Objeto(128)); }   // luchador
DBZ3_HOOK(sub_82136EE0, dbz3eu_sub_82136FE8) { Suelta(ctx, base, orig, 160, 28, kCara + Objeto(16)); }   // cara y bocas

// Igual que la del juego, con 256 entradas por memoria en vez de 128: r3 = paletas, r4 = tarjeta (contada).
DBZ3_HOOK(sub_820AA0F8, dbz3eu_sub_820AA088) {
  if (!REXCVAR_GET(dbz3_modelo_grande)) return orig(ctx, base);
  const uint32_t paletas = ctx.r3.u32, tarjeta = ctx.r4.u32, pila = ctx.r1.u32 - 128;
  for (uint32_t i = 0; i < 4; ++i) {
    PPCContext c = ctx;
    c.r1.u64 = pila;
    c.r3.u64 = pila + 80;
    c.r4.u64 = tarjeta;
    c.r5.u64 = 256 * 48;
    const uint32_t crea = REX_LOAD_U32(REX_LOAD_U32(tarjeta) + 80);
    c.ctr.u64 = crea;
    [&](PPCContext& ctx) { REX_CALL_INDIRECT_FUNC(crea); }(c);
    c = ctx;
    c.r1.u64 = pila;
    c.r3.u64 = paletas + 4 + 8 * i;
    c.r4.u64 = pila + 80;
    DBZ3_CALL2(sub_820A2FD8, dbz3eu_sub_820A2C00)(c, base);
    if (const uint32_t cuenta = REX_LOAD_U32(pila + 84)) {
      c = ctx;
      c.r1.u64 = pila;
      c.r3.u64 = cuenta;
      DBZ3_CALL_EU(sub_82080750)(c, base);
    }
  }
  if (Sonda()) REXLOG_INFO("sonda modelo: paletas de 256 huesos en {:08X}", paletas);
}

// Pedir memoria: r3 = bytes, r4 = clase, r5 = nombre, r6 = dueno. Como el resto del monton, solo desde el hilo del juego.
DBZ3_HOOK(sub_82089F58, dbz3eu_sub_82089F20) {
  PPCContext c = ctx;
  orig(ctx, base);
  const uint32_t pide = c.r3.u32, clase = c.r4.u32, dueno = c.r6.u32, n = (pide + 63) & ~63u;
  if (ctx.r3.u32 || pide > 0x10000000u || !REXCVAR_GET(dbz3_modelo_grande)) return;   // mas de 256 MB: peticion mala
  c.r3.u64 = n + 128;
  DBZ3_CALL2(sub_822F6608, dbz3eu_sub_822F4DD8)(c, base);
  const uint32_t bruto = c.r3.u32;
  if (!bruto) return;
  // Cabecera como la del monton pero sin vecinos: asi sub_82089C10 la suelta con sus cuentas y no une nada.
  const uint32_t p = (bruto + 127) & ~63u, bloque = p - 32, ficha = p - 64;
  std::memset(base + ficha, 0, 64);
  REX_STORE_U32(bloque, 0u - n);
  REX_STORE_U32(bloque + 24, ficha);
  REX_STORE_U32(bloque + 28, 0xD2ACD2ACu);
  REX_STORE_U32(ficha, 0xD2ACD2ACu);
  REX_STORE_U32(ficha + 4, dueno);
  REX_STORE_U32(ficha + 16, clase == 1);
  REX_STORE_U32(kBloques, REX_LOAD_U32(kBloques) + 1);
  if (!clase) REX_STORE_U32(kBloques0, REX_LOAD_U32(kBloques0) + 1);
  REX_STORE_U32(kEnUso, REX_LOAD_U32(kEnUso) + n);
  g_fuera[p] = bruto;
  static int avisos = 0;
  if (avisos++ < 20 || Sonda())
    REXLOG_INFO("dbz3 modelo grande: memoria del juego llena ({} B en uso): {} B aparte en {:08X}, van {}",
                REX_LOAD_U32(kEnUso), n, p, g_fuera.size());
  ctx.r3.u64 = p;
}

DBZ3_HOOK(sub_82089C10, dbz3eu_sub_82089BD8) {
  uint32_t bruto = 0;
  if (!g_fuera.empty())
    if (const auto it = g_fuera.find(ctx.r3.u32); it != g_fuera.end()) bruto = it->second, g_fuera.erase(it);
  orig(ctx, base);
  if (!bruto) return;
  PPCContext c = ctx;
  c.r3.u64 = bruto;
  DBZ3_CALL2(sub_822F6578, dbz3eu_sub_822F4D48)(c, base);
}

// PRUEBA: DBZ3_TEST_MONTON_MB=40 arranca con menos memoria que los 150 MB del juego, para llenarla enseguida.
DBZ3_HOOK(sub_82089EB0, dbz3eu_sub_82089E78) {
  if (const char* mb = std::getenv("DBZ3_TEST_MONTON_MB")) ctx.r3.u64 = std::min(ctx.r3.u32, uint32_t(std::atoi(mb)) << 20);
  orig(ctx, base);
}

// Pila de matrices del juego: 32 niveles. Un hueso colgado de otros ~30 la llenaba: apilar no hacia nada, desapilar si,
// y la cuenta acababa escrita encima (cierre medido con 60 huesos en fila). Del 33 en adelante va en memoria aparte.
namespace {
constexpr uint32_t kMatriz = 0x8238A750, kTope = 0x8238AFD0, kNivel = 0x8238AFD4;   // iguales en US y EU
constexpr uint32_t kNiveles = 32, kMas = 512;
uint32_t g_mas = 0;   // no se suelta: 32 KB, una vez
uint32_t Hueco(uint32_t n) { return n <= kNiveles ? kMatriz + 64 * (n + 1) : g_mas + 64 * (n - kNiveles - 1); }
}  // namespace

void dbz3_torneo_vs_fila(PPCContext& ctx, uint8_t* base);   // roster_ext.cpp: figura de un anadido en el VS del Torneo

DBZ3_HOOK(sub_8208A230, dbz3eu_sub_8208A1F8) {   // apila la actual y pone la de r3 (0 = la misma)
  dbz3_torneo_vs_fila(ctx, base);
  const uint32_t n = REX_LOAD_U32(kNivel) + 1, otra = ctx.r3.u32;
  if (int32_t(n) <= int32_t(kNiveles) || n > kNiveles + kMas || !REXCVAR_GET(dbz3_modelo_grande)) return orig(ctx, base);
  if (!g_mas) {
    PPCContext c = ctx;
    c.r3.u64 = 64 * kMas;
    DBZ3_CALL2(sub_822F6608, dbz3eu_sub_822F4DD8)(c, base);
    if (!(g_mas = c.r3.u32)) return orig(ctx, base);
    REXLOG_INFO("dbz3 modelo grande: huesos en mas de {} niveles: pila ampliada a {}", kNiveles, kNiveles + kMas);
  }
  REX_STORE_U32(kNivel, n);
  REX_STORE_U32(kTope, Hueco(n));
  std::memcpy(base + Hueco(n), base + kMatriz, 64);
  if (otra) std::memcpy(base + kMatriz, base + otra, 64);
  ctx.r3.s64 = -1;
}

DBZ3_HOOK(sub_8208A2C0, dbz3eu_sub_8208A288) {   // desapila r3 niveles y repone la matriz
  const uint32_t antes = REX_LOAD_U32(kNivel), n = antes - ctx.r3.u32;
  if (int32_t(antes) <= int32_t(kNiveles) || int32_t(n) < 0) return orig(ctx, base);
  REX_STORE_U32(kNivel, n);
  REX_STORE_U32(kTope, Hueco(n));
  std::memcpy(base + kMatriz, base + Hueco(n + 1), 64);
  ctx.r3.s64 = -1;
}

DBZ3_HOOK(sub_8208A118, dbz3eu_sub_8208A0E0) {   // tira r3 niveles sin tocar la matriz
  const uint32_t antes = REX_LOAD_U32(kNivel), n = antes - ctx.r3.u32;
  if (int32_t(antes) <= int32_t(kNiveles) || int32_t(n) < 0) return orig(ctx, base);
  REX_STORE_U32(kNivel, n);
  REX_STORE_U32(kTope, Hueco(n));
  ctx.r3.s64 = -1;
}
