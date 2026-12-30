// SPDX-License-Identifier: MIT
namespace dbz3::vuelo_du::nativo::escena {
namespace {
std::atomic<long long> tituloHasta{0};
std::atomic<bool> tituloListo{false}, tituloFallo{false};
}  // namespace
void SalirPortada() {
  if (tituloHasta.load()) tituloHasta = -1;
  tituloFallo = false;
}
bool PortadaDisponible() { return !dbz3::g_guest_eu && !tituloFallo.load(); }
bool PedirPortada() {
  tituloHasta = MsNarr() + 600;
  return tituloListo;
}
bool Portada(PPCContext& ctx, uint8_t* base) {
  static thread_local bool dentro = false;
  if (!tituloHasta.load(std::memory_order_relaxed) || dbz3::g_guest_eu || dentro) return false;
  const auto ahora = MsNarr();
  auto hasta = tituloHasta.load();
  if (ahora > hasta && tituloHasta.compare_exchange_strong(hasta, 0)) {
    tituloListo = false;
    if (g_esc && g_esc->clave == "AR_portada") SoltarTodo(ctx, base);
    return false;
  }
  if (g_esc && g_esc->clave != "AR_portada") return false;
  static uint32_t anterior = ~0u;
  const uint32_t cuadro = REX_LOAD_U32(0x8238D6B4u);
  if (anterior == cuadro) return true;
  anterior = cuadro;
  dentro = true;
  auto c = ctx;
  g_visto = ahora;
  if (!g_esc) {
    auto e = std::make_shared<H3::NatEscena>();
    e->clave = "AR_portada";
    e->version = -340;
    e->ojo[0] = {0, 22.0f, 27};
    e->ojo[1] = {.11f, 22.05f, 27};
    e->dura = 7;
    e->mira[0] = e->mira[1] = {0, 9.44f, 0};
    e->fov = 34.8f;
    auto& f = e->fig.emplace_back();
    f.id = 8;
    f.traje = 0;
    f.giro = -.57f;
    f.pos = {0.f, .49f, 0};
    f.sigue = false;
    g_esc = e;
    Cargar(c, base);
  }
  if (g_fase == kLee) Montar(c, base);
  if (g_fase == kFallo) {
    tituloListo = false;
    tituloFallo = true;
    tituloHasta = -1;
  }
  if (g_fase == kLista) {
    Dibujar(c, base);
    if (!g_cuadros++) {
      g_primera = ahora;
      REXLOG_INFO("MENU34 listo en {} ms", ahora - g_pedida);
    }
    tituloListo = true;
    if (std::getenv("DBZ3_TEST_AR_PORTADA") && !(g_cuadros % 120))
      REXLOG_INFO("MENU34 {} cuadros en {} ms", g_cuadros, ahora - g_primera);
  }
  dentro = false;
  return true;
}
}  // namespace dbz3::vuelo_du::nativo::escena
