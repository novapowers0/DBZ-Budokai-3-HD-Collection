// B2-25, Nave I: el SPX 0x19 auténtico (DATA_CMN[134] #AMB hijo 2) corre en la VM B2 común
// (b2vm::Maquina/Reloj) en vez de los hitos +210/+311. Con dbz3_b2_nave_reanima_pal, guest US,
// partida local; sin la ISO o si la VM se bloquea siguen los hitos.
// Roles como PAL mgr+19C54/58: rol 0 = rival caído (lado físico 1), rol 1 = el otro.
// Las nativas sin homólogo HD verificado se registran como OMITIDAS (con PC): ninguna
// se da por portada; el informe B2_NAVE_OPUS lista la brecha.
// Este archivo se incluye dentro de namespace dbz3::tag (tagteam.cpp).
struct NaveSpx {
  std::unique_ptr<dbz3::b2vm::Maquina> vm;
  dbz3::b2vm::Reloj reloj;
  uint32_t mgr = 0, actor[2]{}, scratch = 0, ki[2]{};
  bool activo = false, camara = false, fin = false;
  std::array<uint8_t, 480> camara_antes{};
  PPCContext* ctx = nullptr;
  uint8_t* base = nullptr;
  std::vector<std::string> omitidas;
  uint32_t semilla = 0x13579BDFu;
  float corte_sonido = -1;  // 1F8C70: segundos de escena hasta cortar el ADX de la 89
  int cuenta_sonido = 0;
};
NaveSpx g_nave_spx;  // sólo hilo del juego

// Con dbz3_b2_nave_reanima_pal la escena la manda el SPX (guest US). DBZ3_TEST_NAVE_SPX=0 vuelve a
// los hitos +210/+311 para comparar.
bool NaveSpxPedido() {
  static const char* e = std::getenv("DBZ3_TEST_NAVE_SPX");
  return !(e && e[0] == '0') && !dbz3::g_guest_eu;
}

// Llamada a una nativa HD con la ABI del intérprete (r4 = tarea, +44 = argumentos),
// con la tabla de roles mgr+35188/35192 = {rol 0, rol 1} sólo durante la llamada.
bool NaveSpxLlamar(void (*fn)(PPCContext&, uint8_t*), const uint32_t* a, size_t n) {
  auto& s = g_nave_spx;
  uint8_t* base = s.base;
  if (!s.scratch || !s.ctx || !s.mgr) return false;
  const uint32_t p0 = REX_LOAD_U32(s.mgr + 35188), p1 = REX_LOAD_U32(s.mgr + 35192);
  REX_STORE_U32(s.mgr + 35188, s.actor[0]);
  REX_STORE_U32(s.mgr + 35192, s.actor[1]);
  std::memset(base + s.scratch, 0, 256);
  REX_STORE_U32(s.scratch + 44, s.scratch + 128);
  for (size_t i = 0; i < n; ++i) REX_STORE_U32(s.scratch + 128 + uint32_t(i) * 4, a[i]);
  PPCContext c = *s.ctx;
  c.r3.u64 = s.scratch + 64;
  c.r4.u64 = s.scratch;
  c.r9.u64 = c.r10.u64 = 0;
  fn(c, base);
  REX_STORE_U32(s.mgr + 35188, p0);
  REX_STORE_U32(s.mgr + 35192, p1);
  return true;
}

// Copia de B2MotorHD::Punto (escenarios_b2_motor.inl): ancla por mapa del modelo.
bool NaveSpxPunto(unsigned rol, int ancla, std::array<float, 3>& p) {
  auto& s = g_nave_spx;
  uint8_t* base = s.base;
  if (rol >= 2) return false;
  const uint32_t x = s.actor[rol];
  if (ancla < 0) { for (unsigned j = 0; j < 3; ++j) p[j] = LoadF(base, x + 64 + 4 * j); return true; }
  if (ancla > 28) return false;
  const uint32_t mod = REX_LOAD_U32(x + 2952), mapa = REX_LOAD_U32(x + 2956);
  if (mod < 0x10000000u || mapa < 0x10000000u) return false;
  const uint32_t tabla = REX_LOAD_U32(mod + 1032);
  const int idx = int16_t(REX_LOAD_U16(mapa + 2u * uint32_t(ancla)));
  if (tabla < 0x10000000u || idx < 0 || idx > 255) return false;
  float v[3];
  for (unsigned j = 0; j < 3; ++j) v[j] = LoadF(base, tabla + 64u * uint32_t(idx) + 48 + 4 * j);
  for (unsigned j = 0; j < 3; ++j) {
    p[j] = LoadF(base, x + 16 * j) * v[0] + LoadF(base, x + 16 * j + 4) * v[1] + LoadF(base, x + 16 * j + 8) * v[2] +
           LoadF(base, x + 48 + 4 * j);
    if (!std::isfinite(p[j])) return false;
  }
  return true;
}

void NaveSpxSonda(const char* fase) {
  auto& s = g_nave_spx;
  uint8_t* base = s.base;
  if (!s.mgr || !std::getenv("DBZ3_TEST_NAVE_HUD_TRAZA")) return;
  uint32_t cam = REX_LOAD_U32(s.mgr + 0x264);
  if (cam < 0x82000000u || cam >= 0x83000000u) cam = REX_LOAD_U32(s.mgr + 0x260);
  if (cam < 0x82000000u || cam >= 0x83000000u) cam = s.mgr + 0x190;
  const uint32_t r = s.actor[0], o = s.actor[1];
  REXLOG_INFO("nave SPX sonda {} cuadro={:.1f} rol0 est={} mov={} xyz=({:.3f},{:.3f},{:.3f}) giro={} | rol1 est={} mov={} "
              "xyz=({:.3f},{:.3f},{:.3f}) giro={} | cam={:08X} ojo=({:.3f},{:.3f},{:.3f}) obj=({:.3f},{:.3f},{:.3f}) fov={:.4f}",
              fase, s.reloj.cuadro, REX_LOAD_U16(r + 3244), REX_LOAD_U16(r + 3252), LoadF(base, r + 64), LoadF(base, r + 68),
              LoadF(base, r + 72), REX_LOAD_U32(r + 6052), REX_LOAD_U16(o + 3244), REX_LOAD_U16(o + 3252), LoadF(base, o + 64),
              LoadF(base, o + 68), LoadF(base, o + 72), REX_LOAD_U32(o + 6052), cam, LoadF(base, cam), LoadF(base, cam + 4),
              LoadF(base, cam + 8), LoadF(base, cam + 16), LoadF(base, cam + 20), LoadF(base, cam + 24), LoadF(base, cam + 52));
}

uint32_t NaveSpxNativa(dbz3::b2vm::Maquina& m, dbz3::b2vm::Tarea& h, uint32_t id, size_t n) {
  namespace v = dbz3::b2vm;
  auto& s = g_nave_spx;
  uint8_t* base = s.base;
  std::array<uint32_t, 8> a{};
  for (size_t i = 0; i < n; ++i) a[i] = m.Arg(h, uint32_t(i));
  const uint32_t pc = h.r[9] - m.Base();
  REXLOG_INFO("nave SPX orden: cuadro={:.1f} id={:X} PC={:X} tarea={} args={:X}/{:X}/{:X}/{:X}/{:X}/{:X}/{:X}/{:X}",
              s.reloj.cuadro, id, pc, h.ranura, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
  auto rol = [&](size_t i) { return i < n && a[i] < 2; };
  auto omitir = [&](const char* motivo) {
    char t[96];
    std::snprintf(t, sizeof t, "%X@%X", id, pc);
    s.omitidas.emplace_back(t);
    REXLOG_WARN("nave SPX orden OMITIDA id={:X} PC={:X}: {}", id, pc, motivo);
    h.r[0] = 0;
    return 1u;
  };
  auto falla = [&](const char* motivo) -> uint32_t {
    m.Fallar(std::string("nave SPX ") + motivo + " id " + std::to_string(id) + " PC " + std::to_string(pc));
  };
  // Cámara de escena (34/31/32/30): DBZ3_TEST_NAVE_SPX_CAMARA=0 la deja omitida para comparar.
  static const bool con_camara = [] { const char* e = std::getenv("DBZ3_TEST_NAVE_SPX_CAMARA"); return !(e && e[0] == '0'); }();
  if (!con_camara && (id == 0x34 || id == 0x31 || id == 0x32 || id == 0x30)) return omitir("camara de escena: ojo NaN/fallo HD");
  switch (id) {
    case 0: case 1: case 0x66: return 1;          // 1FC3A0/1FC390/1C7A10: return 1 literal
    case 0x98: return 1;                          // 1B2040 sólo actúa en ELF2 (grupo 5)
    case 0x2A: if (!rol(0)) return falla("rol"); h.r[0] = uint32_t(int32_t(int8_t(REX_LOAD_U8(s.actor[a[0]] + 8185)))); return 1;
    case 0xBD: if (!rol(0)) return falla("rol"); h.r[0] = REX_LOAD_U32(s.actor[a[0]] + 2980); return 1;
    case 0x124: if (!rol(0)) return falla("rol"); h.r[0] = REX_LOAD_U32(s.actor[a[0]] + 4944); return 1;
    case 0x52: g_nave_hud_oculto = true; return 1;  // 1CB250: ya oculto al instalar (+120)
    case 0xB3: { PPCContext c = *s.ctx; sub_821171B8(c, base); return 1; }
    case 0xA6: { PPCContext c = *s.ctx; c.r3.u64 = 0x02000001; c.r4.u64 = 0; sub_8214F938(c, base); return 1; }
    case 0x2D: { if (!rol(0)) return falla("rol"); PPCContext c = *s.ctx; c.r3.u64 = s.actor[a[0]]; sub_82116808(c, base); return 1; }
    case 0x24: return rol(1) ? 1u : falla("rol");  // visibilidad 1: ambos ya visibles
    case 0xB8: case 0xB9: return rol(1) ? 1u : falla("rol");  // 212560/570: mandos ya bloqueados por PausarNave
    case 0x16: return rol(1) && NaveSpxLlamar(sub_8211D810, a.data(), 2) ? 1u : falla("16");
    case 0x18:  // 1E6430(actor, 0) -> 82103908(actor, 0)
      if (!rol(0)) return falla("rol");
      if (ActionCtxOk(base, s.actor[a[0]])) Call(*s.ctx, base, sub_82103908, s.actor[a[0]], 0);
      return 1;
    case 0xA3: {  // 124EA8/2^31: muestra pseudoaleatoria [0,1)
      static const char* fijo = std::getenv("DBZ3_TEST_NAVE_A3");  // "a,b" para casar el par PCSX2
      static int k = 0;
      float f;
      if (fijo) {
        float x = 0, y = 0;
        std::sscanf(fijo, "%f,%f", &x, &y);
        f = (k++ & 1) ? y : x;
      } else {
        s.semilla = s.semilla * 1103515245u + 12345u;
        f = float(s.semilla >> 1) / 2147483648.f;
      }
      h.f[0] = v::Bits(f);
      return 1;
    }
    case 0xA4: {  // 149D60: distancia euclídea de dos ternas
      float d = 0;
      for (int j = 0; j < 3; ++j) { const float t = v::Float(a[j]) - v::Float(a[3 + j]); d += t * t; }
      h.f[0] = v::Bits(std::sqrt(d));
      return 1;
    }
    case 0x1F: return rol(1) && NaveSpxLlamar(sub_8211CEE8, a.data(), 2) ? 1u : falla("1F");  // +9BD8 -> +6248
    case 0x137: return rol(0) && NaveSpxLlamar(sub_8211CF48, a.data(), 1) ? 1u : falla("137");  // 1F4650 -> 82114650
    case 0x10: {
      if (!rol(4) || (a[3] & ~0x10fu) || (a[3] & 15) > 3) return falla("10");
      std::array<uint32_t, 5> hd{a[0], a[1], a[2], ((a[3] & 15) << 16) | ((a[3] & 0x100) << 16), a[4]};
      return NaveSpxLlamar(sub_8211CD68, hd.data(), 5) ? 1u : falla("10");
    }
    case 0x1C: {
      if (!rol(1)) return falla("rol");
      std::array<uint32_t, 3> hd{a[0], a[0] & 1, a[1]};  // HD: {tiempo, fase, lado}
      if (!NaveSpxLlamar(sub_8211D228, hd.data(), 3)) return falla("1C");
      StoreF(base, s.actor[a[1]] + 6312, float(v::Signo(a[0])));  // 1FB380 sin el x3 de B3
      return 1;
    }
    case 0x1E: {  // 1FB2F0: PS = s16 de la ficha ([actor+F98]+1A = 1000 en PAL)
      if (!rol(0)) return falla("rol");
      const uint32_t x = s.actor[a[0]];
      const float vida = std::min(kNaveVidaPAL, LoadF(base, x + kHpMax));
      StoreF(base, x + kHp, vida);
      const uint32_t d = g_frame.load() - g_nave_ko.load();
      REXLOG_INFO("dbz3 nave: alta PAL ticks={} vida={:.0f} accion={} (SPX 1E PC={:X})", d, vida, REX_LOAD_U16(x + 3244), pc);
      NaveSpxSonda("alta");
      return 1;
    }
    case 0x25: case 0x26: case 0x27: {
      std::array<float, 3> p;
      if (!rol(1) || !NaveSpxPunto(a[1], v::Signo(a[0]), p)) return falla("punto");
      h.f[0] = v::Bits(p[id - 0x25]);
      return 1;
    }
    case 0x34: { PPCContext c = *s.ctx; sub_8211E980(c, base); s.camara = true; return 1; }  // 1CDED0(2) = 820F4370(3)
    case 0x32: return NaveSpxLlamar(sub_8211E8A8, a.data(), 4) ? 1u : falla("32");
    case 0x31: {
      if (a[6] & ~0xffu) return falla("31");
      // Marcos: HD numera los códigos 2/3 al revés que PAL (PAL 1CBCD0: 3 = mundo, 2 = punto medio;
      // HD 820F5B38: 2 = mundo, 3 = punto medio) y su nibble también, así que 0/1/4 pasan tal cual.
      // 2/3 = actor del rol 0 / su contrario: PAL los resuelve por índice físico (+F9C), HD por
      // mgr+35188[código] (en pelea = físico). Con el rol 0 en el lado 1 se intercambian.
      const bool rol0_lado1 = s.actor[0] == Fighter(base, 1);
      auto nib = [&](uint32_t q) { return rol0_lado1 && (q == 2 || q == 3) ? q ^ 1u : q; };
      // Tipo (a7): tabla PAL 3749C0 [1CC500,1CC120,1CBCD0,ret,1CB970,1CB6A0,1CB5E0]; HD 8201EB14
      // [5708,ret,5940,5B38,ret,5D80,5F40] por contenido (5D80 = 1CB970 con la división por p0,
      // 5F40 = 1CB6A0 con la mezcla p1). HD = PAL + 1. Sin esto el tipo 5 caía en 5D80: ojo NaN
      // (0/0 con p0 = 0) y fallo en mgr+35196 (lr 820F5DCC), corridas 200959/201738.
      if (a[7] < 1 || a[7] > 6) return falla("31 tipo");
      std::array<uint32_t, 8> hd = a;
      hd[6] = (nib((a[6] >> 4) & 15) << 20) | (nib(a[6] & 15) << 16);
      hd[7] = a[7] + 1;
      if (!NaveSpxLlamar(sub_8211E6F8, hd.data(), 8)) return falla("31");
      NaveSpxSonda("encuadre");
      return 1;
    }
    case 0x30: {  // 1FAA00 = 1CDED0(0, {0,0,2,2,0,0,1}) -> 8211E6A0(1): cámara de pelea
      const uint32_t uno = 1;
      if (!NaveSpxLlamar(sub_8211E6A0, &uno, 1)) return falla("30");
      s.camara = false;
      return 1;
    }
    case 0x83: return omitir("1F18D0 sin homologo HD verificado");
    case 0x89: {
      // 1FA120: 1F86F0(a2, a1) suena ADX (canal 3 para a2/100 = 3: tabla ELF 3748C0[0x35] =
      // {113,115,116,117,118,114}, id | 0x20000 = ADX_US.AFS, igual que la 84 del motor), y la tarea
      // 1F8C70 lo corta cuando cuenta*delta >= a0 (61,0).
      static const int tabla35[6] = {113, 115, 116, 117, 118, 114};
      if (v::Signo(a[2]) / 100 != 3 || a[1] >= 6) return falla("89 banco");
      dbz3::pasarela::OirAdxPs2(dbz3::pasarela::IsoPs2(1), "ADX_US.AFS", tabla35[a[1]],
                                REXCVAR_QUERY(bool, audio_mute) ? 0.f : 1.f, false);
      s.corte_sonido = v::Float(a[0]);
      s.cuenta_sonido = 0;
      return 1;
    }
    case 0x10C: return omitir("limpieza 20C9C0: 820D3088 hace mas (no sustituir a ciegas)");
    case 0x65: return omitir("1C89A0(5) sin homologo HD verificado");
    case 0x12C: return omitir("1F92E0 sin homologo HD verificado");
    case 0x2C: return omitir("1EF060 sin homologo HD verificado");
    case 0xC5: return omitir("actor+9F8/9FC sin homologo HD verificado");
    default: return falla("sin consumidor");
  }
}

void NaveSpxTerminar(const char* motivo) {
  auto& s = g_nave_spx;
  if (!s.activo) return;
  uint8_t* base = s.base;
  const bool normal = s.fin;
  if (s.vm) s.vm->Parar();
  if (s.corte_sonido >= 0) { dbz3::pasarela::CallarAdxPs2(); s.corte_sonido = -1; }
  if (s.mgr && REX_LOAD_U32(dbz3::GA(0x823D6CF4)) == s.mgr) {
    if (s.camara) std::memcpy(base + s.mgr + 160, s.camara_antes.data(), s.camara_antes.size());
    for (unsigned i = 0; i < 2; ++i) REX_STORE_U32(s.actor[i] + 6100, s.ki[i]);  // el SPX no gasta ki
  }
  std::string om;
  for (const auto& o : s.omitidas) om += o + " ";
  REXLOG_INFO("nave SPX fin: {} normal={} cuadro={:.1f} VM='{}' omitidas={} [{}]", motivo, normal, s.reloj.cuadro,
              s.vm ? s.vm->Error() : "", s.omitidas.size(), om);
  s.activo = false;
  s.vm.reset();
}


bool NaveSpxIniciar(PPCContext& ctx, uint8_t* base, uint32_t rival) {
  auto& s = g_nave_spx;
  if (s.activo) return false;
  const std::vector<uint8_t>& spx = dbz3::pasarela::nave::Spx19Nave();
  auto u = [&](size_t o) { return o + 4 <= spx.size() ? uint32_t(spx[o]) | spx[o + 1] << 8 | spx[o + 2] << 16 | uint32_t(spx[o + 3]) << 24 : 0u; };
  if (spx.size() != 12824 || u(0x14) != 0x88 || (u(0x20 + 4 * 0x19) & 0x0FFFFFFF) != 0x2C98) {
    REXLOG_WARN("nave SPX: DATA_CMN[134]/2 no disponible o distinto ({} B): se sigue la ruta por hitos", spx.size());
    return false;
  }
  if (!s.scratch && rex::Runtime::instance()) s.scratch = rex::Runtime::instance()->memory()->SystemHeapAlloc(256, 32);
  s.mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!s.scratch || !s.mgr || rival != Fighter(base, 1)) return false;
  s.actor[0] = rival;
  s.actor[1] = Fighter(base, 0);
  s.ctx = &ctx;
  s.base = base;
  s.fin = s.camara = false;
  s.omitidas.clear();
  for (unsigned i = 0; i < 2; ++i) s.ki[i] = REX_LOAD_U32(s.actor[i] + 6100);
  std::memcpy(s.camara_antes.data(), base + s.mgr + 160, s.camara_antes.size());
  s.vm = std::make_unique<dbz3::b2vm::Maquina>(dbz3::b2vm::Configurar());
  s.reloj = {};
  if (!s.vm->Cargar(spx, dbz3::b2vm::kTabla)) {
    REXLOG_WARN("nave SPX: carga rechazada: {}", s.vm->Error());
    s.vm.reset();
    return false;
  }
  s.reloj.Instalar(*s.vm);
  // Firmas en palabras, leídas del despiece sol7_nave_spx_19.txt (pushes antes de cada builtin).
  static const std::pair<uint32_t, size_t> firmas[] = {
      {0, 3}, {1, 3}, {0x66, 1}, {0x98, 0}, {0x2A, 1}, {0xBD, 1}, {0x124, 1}, {0x52, 0}, {0xB3, 0}, {0xA6, 0},
      {0x2D, 1}, {0x24, 2}, {0xB8, 2}, {0xB9, 2}, {0x16, 2}, {0x18, 1}, {0xA3, 0}, {0xA4, 6}, {0x1F, 2}, {0x137, 1},
      {0x10, 5}, {0x1C, 2}, {0x1E, 1}, {0x25, 2}, {0x26, 2}, {0x27, 2}, {0x34, 0}, {0x32, 4}, {0x31, 8}, {0x30, 0},
      {0x83, 1}, {0x89, 3}, {0x10C, 0}, {0x65, 1}, {0x12C, 2}, {0x2C, 2}, {0xC5, 3}};
  for (const auto& [id, n] : firmas)
    s.vm->Registrar(dbz3::b2vm::kTabla, id, [id = id, n = n](auto& m, auto& h) { return NaveSpxNativa(m, h, id, n); });
  if (s.vm->Iniciar(0x19) < 0) {
    REXLOG_WARN("nave SPX: Iniciar(0x19) fallo: {}", s.vm->Error());
    s.vm.reset();
    return false;
  }
  s.activo = true;
  REXLOG_INFO("nave SPX: inicio entrada 0x19 (12824 B, base 0x88, PC 0x2C98) rol0={:08X} rol1={:08X}", s.actor[0], s.actor[1]);
  NaveSpxSonda("inicio");
  return true;
}

// Un paso por tick de pelea (60 Hz = 1 cuadro de escena; PAL suma 1,2 por campo de 50 Hz).
// Devuelve true mientras la escena siga viva.
bool NaveSpxPaso(PPCContext& ctx) {
  auto& s = g_nave_spx;
  if (!s.activo) return false;
  s.ctx = &ctx;
  s.reloj.delta = 1;
  // Prueba (DBZ3_TEST_NAVE_SPX_FOTO=N): congela el hilo del juego 2,5 s al empezar el cuadro N+1,
  // con el cuadro N ya presentado, para fotografiar el mismo instante que el campo PAL.
  if (static const char* foto = std::getenv("DBZ3_TEST_NAVE_SPX_FOTO"); foto && s.reloj.cuadro == float(std::atoi(foto))) {
    NaveSpxSonda("foto");
    REXLOG_INFO("nave SPX foto detenida cuadro={:.1f}", s.reloj.cuadro);
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));
  }
  s.reloj.cuadro += 1;  // PAL 1D4630: el reloj avanza antes del guion
  if (s.corte_sonido >= 0 && float(++s.cuenta_sonido) * s.reloj.delta >= s.corte_sonido) {
    dbz3::pasarela::CallarAdxPs2();
    s.corte_sonido = -1;
  }
  const bool ok = s.vm->Tick();
  if (const float c = s.reloj.cuadro; c == 30.f || c == 60.f || c == 100.f || c == 130.f || c == 160.f) NaveSpxSonda("muestra");
  if (!ok || s.vm->Bloqueada()) { NaveSpxTerminar("bloqueo"); return false; }
  if (!s.vm->Viva()) { s.fin = true; NaveSpxTerminar("guion finalizado"); return false; }
  return true;
}
