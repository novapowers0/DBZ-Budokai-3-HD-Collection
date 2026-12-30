// Cabecera forzada exclusivamente en dbz3_eu_recomp.*.cpp de la build dual (Windows dual).
// La incluye src/net/rollback_eu.cmake desde CMakeLists.txt.
#pragma once
#include "generated_eu/dbz3_eu_pch.h"
#include <string_view>
#include "src/net/rb_store.h"

// Estas sentencias no consumen el resultado volatile de la asignacion.
// Se mantiene el orden de RBW_LOG, la conversion big-endian y el espejo fisico.
#undef REX_STORE_U8
#undef REX_STORE_U16
#undef REX_STORE_U32
#undef REX_STORE_U64
#define DBZ3_EU_STORE(x, val, T) do { \
  RBW_LOG(x, sizeof(T)); \
  *(volatile T*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)) = (val); \
} while (false)
#define REX_STORE_U8(x,y)  DBZ3_EU_STORE(x, y, u8)
#define REX_STORE_U16(x,y) DBZ3_EU_STORE(x, __builtin_bswap16(y), u16)
#define REX_STORE_U32(x,y) DBZ3_EU_STORE(x, __builtin_bswap32(y), u32)
#define REX_STORE_U64(x,y) DBZ3_EU_STORE(x, __builtin_bswap64(y), u64)

namespace rbw {
constexpr uint32_t EuFunction(std::string_view name) {
  if (name.starts_with("__imp__")) name.remove_prefix(7);
  if (!name.starts_with("dbz3eu_sub_") || name.size() != 19) return 0;
  return Hex(name.data() + 7);
}
static_assert(EuFunction("__imp__dbz3eu_sub_82092728") == 0x82092728u);
static_assert(EuFunction("dbz3eu_sub_822F3E90") == 0x822F3E90u);
static_assert(EuFunction("__imp__dbz3eu_savegprlr_14") == 0);
}  // namespace rbw

// Misma instrumentacion que US, con el prefijo del generador EU.
#undef REX_FUNC_PROLOGUE
#define REX_FUNC_PROLOGUE()                                                \
  [[maybe_unused]] constexpr uint32_t rbw_fn = rbw::EuFunction(__func__);   \
  if (__builtin_expect(rbw::g_on, 0) && rbw::g_enter(rbw_fn, ctx)) return; \
  __builtin_assume(((size_t)base & 0x1F) == 0)
