// Sólo se incluye en campaigns.cpp. El hilo de DU publica números,
// nunca punteros de malla ni referencias a memoria del juego.
namespace dbz3::rpg { int ViajeroDelMapa(int slot, int cual = 0); }
namespace dbz3::vuelo_du::nativo { bool Lleva(); }
namespace dbz3::vuelo_du {
namespace {
std::mutex candado;
Seguimiento seguimiento;
long long fecha = -1;
uint64_t serie = 0;
}
void Cortar() {
  std::lock_guard lk(candado);
  ++serie;
  fecha = -1;
  seguimiento.Salir();
}
bool Leer(Figura& f) {
  std::lock_guard lk(candado);
  if (fecha < 0 || campaigns::AhoraMs()-fecha > 90) return false;
  f = seguimiento.Ver();
  return f.piloto.id >= 0;
}
static uint64_t Inicio() {
  std::lock_guard lk(candado);
  return serie;
}
static void TrasVuelo(uint8_t* base, uint32_t tarea, int slot, uint64_t turno) {
  if (nativo::Lleva()) { Cortar(); return; }   // lo dibuja el juego (heroe_vuelo_nativo.inl)
  constexpr GA mapa = 0x82479A60;
  const uint32_t b = GA(0x8247A9B0) + 128 + 4624*uint32_t(slot);
  if (!tarea || REX_LOAD_U32(tarea+28) != uint32_t(GA(0x821C4DA0)) ||
      REX_LOAD_U32(GA(0x8234DD1C)) != 0xffffffffu ||
      // Durante la transición de entrada (8) el fondo todavía está en negro.
      // La figura superpuesta no participa en el fundido de la escena.
      REX_LOAD_U32(mapa+216) == 8 ||
      REX_LOAD_U8(GA(0x824A58A0)) != slot || REX_LOAD_U32(mapa+180) != b ||
      REX_LOAD_U8(b+4577) != slot || campaigns::DuCover() || campaigns::CruceEnMapa()) {
    Cortar(); return;
  }
  Muestra m;
  m.id = rpg::ViajeroDelMapa(slot);
  if (m.id < 0) { Cortar(); return; }
  auto real = [&](uint32_t dir) {
    const uint32_t bits = REX_LOAD_U32(dir);
    float v; std::memcpy(&v,&bits,sizeof v); return v;
  };
  m.slot = slot; m.tarea = tarea; m.avatar = REX_LOAD_U32(mapa+184);
  m.planeta = REX_LOAD_U8(b+4576);
  m.modo = int(REX_LOAD_U32(mapa+224));
  m.anim = int(REX_LOAD_U32(mapa+192) & 0xffffu);
  m.rumbo = (REX_LOAD_U32(b+4560) & 0xffffu)*(tau/65536.f);
  m.x = real(b+4544); m.y = real(b+4548); m.z = real(b+4552);
  for (uint32_t i = 0; i < 16; ++i) m.vista[i] = real(mapa+352+4*i);
  // sub_82084FB0 y sub_821C4DA0/3B88, mismos datos en US y EU.
  m.fx = real(0x82389470u+48); m.fy = real(0x82389470u+52);
  const float dt = real(0x8238A60Cu)/60.f;
  const long long ahora = campaigns::AhoraMs();
  bool abrir = false;
  {
    std::lock_guard lk(candado);
    if (turno != serie) return;  // hubo un corte dentro de orig
    abrir = fecha < 0 || ahora-fecha > 90;
    if (abrir) seguimiento.Salir();
    if (!seguimiento.Paso(m,dt)) { fecha = -1; return; }
    fecha = ahora;
  }
  if (abrir) modos::AsegurarPanel();
}
} // namespace dbz3::vuelo_du
