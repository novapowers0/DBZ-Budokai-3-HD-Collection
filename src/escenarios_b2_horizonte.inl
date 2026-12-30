// Incluir a nivel de fichero antes de DBZ3_HOOK_EU(sub_820CBC90).
// Requiere el ZDD sin reubicar, antes de que el guest prepare los buffers.
namespace dbz3::escenarios {
namespace {
REXCVAR_DEFINE_BOOL(dbz3_b2_nieve_horizonte_pal, true, "DBZ3/Dev",
                    "Nieve B2: orientar la superficie opaca de la avalancha como en PAL (recargar escenario)");

// PAL 1AC610 -> 140A40 -> 141FE0. En el campo 17958 la raiz 0 esta
// activa, zona 0 y sin AMP. La proyeccion de las caras opuestas de NADARE1
// reproduce las dos franjas HD, incluso el hueco. Corregir solo el sentido
// de la lista de triangulos; NADARE2 (translucida) es otro dibujo.
static bool OrientarNadare1(uint8_t* base, uint32_t zdd) {
  // El grafo del ZDD viene despues de los modelos (escenarios_convertir.py:
  // mdd_a_zdd). Verificar tambien la memoria antes de seguir offsets relativos.
  if (zdd < 0x40000000u || zdd > 0x50000000u - 64 || zdd % 4) return false;
  auto* heap = g_mem->LookupHeap(zdd);
  rex::memory::HeapAllocationInfo info{};
  if (!heap || !heap->QueryRegionInfo(zdd, &info) || info.base_address > zdd ||
      !(info.state & rex::memory::kMemoryAllocationCommit) ||
      !(info.protect & rex::memory::kMemoryProtectRead) ||
      !(info.protect & rex::memory::kMemoryProtectWrite)) return false;
  // QueryRegionInfo cuenta la primera pagina entera aunque zdd no este alineado.
  const uint64_t fin = uint64_t(zdd - zdd % heap->page_size()) + info.region_size;
  auto cabe = [&](uint32_t off, uint32_t n) {
    const uint64_t end = uint64_t(zdd) + off + n;
    return off % 4 == 0 && end <= fin && end <= 0x50000000u;
  };
  if (!cabe(0, 64) || std::memcmp(base + zdd, "#ZDD", 4) ||
      REX_LOAD_U32(zdd + 4) != 2 || REX_LOAD_U32(zdd + 8) != 7) return false;
  const uint32_t objetos = REX_LOAD_U32(zdd + 32), raices = REX_LOAD_U32(zdd + 36);
  if (!cabe(objetos, 8) || raices < objetos + 8 || !cabe(raices, 7 * 4)) return false;
  const uint32_t raiz = REX_LOAD_U32(zdd + raices);
  if (raiz < raices + 7 * 4 || !cabe(raiz, 32)) return false;
  const uint32_t modelo = REX_LOAD_U32(zdd + raiz + 8);
  // Perfil CMN 61 convertido con amo2awo.py (build_awg). Unico AWG de
  // esta raiz. La firma incluye los descriptores, VB, IB y paleta completa;
  // rechaza tambien una segunda aplicacion sobre los indices ya invertidos.
  constexpr uint32_t inicio = 384, bytes = 245900 + 4;
  if (modelo < 64 || !cabe(modelo, inicio + bytes) || modelo + inicio + bytes > objetos) return false;
  const uint32_t awo = zdd + modelo, g = awo + inicio;
  if (std::memcmp(base + awo, "#AWO", 4) || REX_LOAD_U32(awo + 24) != 1 ||
      REX_LOAD_U32(awo + 28) != 208 || REX_LOAD_U32(awo + 208) != inicio ||
      std::memcmp(base + g, "#AWG", 4)) return false;
  uint64_t hash = 14695981039346656037ull;
  for (uint32_t i = 0; i < bytes; ++i) hash = (hash ^ base[g + i]) * 1099511628211ull;
  if (hash != 0xcfd3559f5cd5d712ull) return false;
  const uint32_t parte = g + 3520;
  if (std::memcmp(base + parte + 57, "BBSNWA02_NADARE1", sizeof("BBSNWA02_NADARE1")) ||
      REX_LOAD_U32(parte + 32) != 4 || REX_LOAD_U32(parte + 48) != 8808 ||
      REX_LOAD_U32(parte + 52) != 264 || REX_LOAD_U32(g + 48) != 220460) return false;
  const uint32_t ib = g + REX_LOAD_U32(g + 48) + 2 * REX_LOAD_U32(parte + 48);
  for (uint32_t i = 0; i < 264; ++i) {
    const uint32_t p = ib + 6 * i;
    const uint16_t b = REX_LOAD_U16(p + 2), c = REX_LOAD_U16(p + 4);
    REX_STORE_U16(p + 2, c);
    REX_STORE_U16(p + 4, b);
  }
  return true;
}

void HorizonteNieveB2(uint8_t* base, uint32_t zdd) {
  if (!REXCVAR_GET(dbz3_b2_nieve_horizonte_pal) || !REXCVAR_GET(dbz3_b2_transicion_nieve) ||
      dbz3::g_guest_eu || !g_mem || g_activa < kSerie || g_activa >= Total() ||
      g_altas[size_t(g_activa - kSerie)].entrada != kEntradaNieveD12 || dbz3::net::Session::Get().active()) return;
  if (OrientarNadare1(base, zdd))
    REXLOG_INFO("dbz3 B2 Nieve horizonte PAL: NADARE1 264 triangulos, ZDD={:08X}", zdd);
  else
    REXLOG_WARN("dbz3 B2 Nieve horizonte PAL: perfil no reconocido, sin cambio ZDD={:08X}", zdd);
}
}  // namespace
}  // namespace dbz3::escenarios
