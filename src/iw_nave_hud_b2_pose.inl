// Nave I. El marcador y la pose observan el mismo KO del rival (tag::CaidaNave).
// No se cambia el SPX, el controlador de acciones, la física ni el ACM compartido.
namespace pose_nave {
constexpr int kCell = 20;
constexpr int kEscalaCell = 11000;  // 003892A0[20] PAL, diezmilésimas
constexpr float EscalaCell(int guardada, float elf) {
  if (std::isfinite(elf) && elf > .2f && elf < 3.f) return elf;
  return guardada == kEscalaCell ? float(guardada) / 10000.f : 1.f;
}
float EscalaElfCell() {
  const auto& elf = ElfB2();
  constexpr size_t off = 0x3892A0 - 0x100000 + 0x80 + 4 * kCell;
  return off + 4 <= elf.size() ? std::bit_cast<float>(U32(elf, off)) : 0.f;
}
std::atomic<float> escala_cell{1.f};

struct Muestra { int clip; float cuadro; };
// 1DB370 -> 1DB060. PAL 11289: 16/40. 11339: B8/1C/1E y 17/41
// en t=0. 11373: reposo. 175 campos desde KO a 50 Hz son 210 ticks HD.
constexpr Muestra MuestraPal(int ticks, int accion, int codigo, float tiempo) {
  if (ticks >= 0 && ticks < 210 && accion == 18 && codigo == 42 && tiempo >= 0.f && std::isfinite(tiempo))
    return {99, std::min(tiempo, 59.f)};
  if (ticks >= 210 && ticks < 251 && accion == 19 && codigo == 43) {
    const int campo = (ticks - 210) * 5 / 6;
    return {100, std::min(float(campo) * 1.2f, 39.f)};
  }
  return {-1, 0.f};
}

// ANM0 contiene las pistas de cuerpo de los cinco escenarios B2TZ.
// Conservar únicamente los dos clips verificados. El acceso a disco queda
// fuera del hilo de animación y se descarta un banco ajeno o incompleto.
struct Clave {
  float t;
  std::array<uint16_t, 3> giro{};
  std::array<float, 3> pos{};
};
using Pista = std::vector<Clave>;
struct Hueso {
  std::string sufijo;
  Pista giro[2], pos[2];
};
struct Banco {
  std::array<Hueso, 42> huesos;
  bool listo = false;
};
std::string_view Sufijo(const uint8_t* p) {
  const char* s = reinterpret_cast<const char*>(p);
  const auto fin = std::find(s, s + 32, '\0');
  const auto guion = std::find(s, fin, '_');
  const auto inicio = guion == fin ? s : guion + 1;
  return {inicio, size_t(fin - inicio)};
}
bool LeerBanco(const dbz3::escenarios::b2::Recurso& r, Banco& banco) {
  const auto a = r.Bloque(8), b = r.Bloque(11);
  if (a.n != 1829216 || b.n != 155616 || Crc32(a) != 0xfeea4566 || Crc32(b) != 0xf83e147a ||
      a.U(24,true) != 42 || !a.Rango(a.U(28,true), 42*32)) return false;
  for (int k = 0; k < 2; ++k) {
    const size_t desc = b.U(size_t(b.U(20)) + (40+k)*4);
    if (!desc || b.U(desc) != uint32_t(99+k)) return false;
    const size_t t = size_t(a.U(20,true)) + 16*(99+k);
    const size_t tabla = a.U(t+12,true);
    const uint32_t nf = k ? 40 : 60;
    if (a.U(t,true) != 9 || a.U(t+8,true) != nf || !a.Rango(tabla,42*8)) return false;
    int pistas = 0;
    for (size_t j = 0; j < 42; ++j) {
      auto& h = banco.huesos[j];
      h.sufijo = Sufijo(a.p + a.U(28,true) + 32*j);
      for (int p = 0; p < 2; ++p) {
        const size_t o = a.U(tabla + 8*j + 4*p,true);
        if (!o) continue;
        const uint32_t n = a.U(o+8,true), paso = p ? 16 : 8;
        if (n < 2 || n > nf || a.U(o+4,true) != 1 || !a.Rango(o,12+n*paso)) return false;
        auto& dst = p ? h.pos[k] : h.giro[k];
        for (size_t i = 0; i < n; ++i) {
          const size_t q = o + 12 + i*paso;
          Clave c{float(a.U(q,true) >> (p ? 0 : 16))};
          if (c.t >= nf || (!dst.empty() && dst.back().t >= c.t)) return false;
          for (int e = 0; e < 3; ++e) {
            if (p) c.pos[e] = a.F(q + 4 + 4*e);
            else c.giro[e] = uint16_t(uint16_t(a.p[q+2+2*e]) << 8 | a.p[q+3+2*e]);
          }
          dst.push_back(c);
        }
        if (dst.front().t != 0 || dst.back().t != nf-1) return false;
        ++pistas;
      }
    }
    if (pistas != 29) return false;
  }
  return true;
}
const Banco& Pistas() {
  static const Banco banco = [] {
    for (const auto& sitio : kEscenas2) {
      if (!sitio.alta) continue;
      const auto dir = dbz3::ModsRoot() / sitio.alta;
      std::error_code ec;
      if (std::filesystem::exists(dir / ".disabled", ec) || ec) continue;
      dbz3::escenarios::b2::Recurso r;
      std::string error;
      Banco b;
      if (dbz3::escenarios::b2::Cargar(dir / "transicion_b2.b2t", r, error) && LeerBanco(r,b)) {
        b.listo = true;
        return b;
      }
    }
    REXLOG_WARN("dbz3 nave: sin pistas PAL 99/100 compatibles, se conserva la pose HD");
    return Banco{};
  }();
  return banco;
}
template<class F> void Muestrear(const Pista& p, float t, F aplicar) {
  if (p.empty()) return;
  auto b = std::lower_bound(p.begin()+1, p.end(), t, [](const auto& c, float f) {return c.t < f;});
  if (b == p.end()) --b;
  const auto& a = *(b-1);
  aplicar(a, *b, std::clamp((t-a.t)/(b->t-a.t), 0.f, 1.f));
}
}  // namespace pose_nave

void RestaurarEscalaCellNave() {
  const int guardada = LeerProgreso("nave_cell_escala_1e4", 0);
  pose_nave::escala_cell = pose_nave::EscalaCell(guardada, pose_nave::EscalaElfCell());
  if (std::getenv("DBZ3_TEST_NAVE_HUD_TRAZA"))
    REXLOG_INFO("dbz3 nave: Cell al entrar escala={:.4f} guardada={}",pose_nave::escala_cell.load(),guardada);
}
void GuardarEscalaCellNave() {
  if (pose_nave::EscalaElfCell() != 1.1f) return;
  pose_nave::escala_cell = 1.1f;
  if (LeerProgreso("nave_cell_escala_1e4", 0) != pose_nave::kEscalaCell)
    GuardarProgreso("nave_cell_escala_1e4", pose_nave::kEscalaCell);
  if (std::getenv("DBZ3_TEST_NAVE_HUD_TRAZA"))
    REXLOG_INFO("dbz3 nave: Cell seleccionado escala={:.4f} guardada={}",pose_nave::escala_cell.load(),
                LeerProgreso("nave_cell_escala_1e4", 0));
}
std::atomic<bool> g_pose_nave_activa{false};
std::atomic<bool> g_pose_nave_cell{false};
void PrepararPoseNave(bool prueba_i) {
  g_pose_nave_activa = false;
  if (!prueba_i || !REXCVAR_GET(dbz3_b2_nave_pose_pal) || !REXCVAR_GET(dbz3_b2_nave_reanima_pal) ||
      !pose_nave::Pistas().listo) return;
  g_pose_nave_cell = g_r3 == B3DeB2(pose_nave::kCell);
  g_pose_nave_activa = true;
}

// 820FAF40 / EU 820FB040 llama a 8208C5B0 justo antes de componer la
// jerarquía. Evaluar las pistas PAL en una copia del plano local de 64 B
// por hueso. El evaluador y los índices de búsqueda de B3 quedan intactos.
void ComponerPoseNave(PPCContext& ctx, uint8_t* base, Dbz3GuestFn orig) {
  using namespace pose_nave;
  const uint32_t mod = ctx.r3.u32, x = ctx.r30.u32 - 0x650;
  const int ticks = dbz3::tag::CaidaNave(x);
  if (ticks < 0 || mod < 0x10000000u || mod >= 0xeffff000u || dbz3::net::Session::Get().active() ||
      REX_LOAD_U32(x+0x650+0x538) != mod) return orig(ctx,base);
  const auto m = MuestraPal(ticks, REX_LOAD_U16(x+3244), REX_LOAD_U32(x+2928),
                            std::bit_cast<float>(uint32_t(REX_LOAD_U32(x+3160))));
  if (m.clip < 0) return orig(ctx,base);
  const auto n = REX_LOAD_U32(mod+1048), plano = REX_LOAD_U32(mod+1068), acm = REX_LOAD_U32(mod+1132);
  if (!n || n > 128 || plano < 0x10000000u || plano > 0xefffe000u ||
      acm < 0x10000000u || acm > 0xeffff000u || (REX_LOAD_U32(acm) & 0xFFFFFF) != 0x41434D) return orig(ctx,base);
  const auto nb = REX_LOAD_U32(acm+24), p = REX_LOAD_U32(acm+28);
  const uint32_t nombres = p && p < 0x10000000u ? acm+p : p;
  if (!nb || nb > 128 || nombres < 0x10000000u || nombres > 0xeffff000u) return orig(ctx,base);
  const auto& banco = Pistas();
  std::array<const Hueso*,128> mapa{};
  int vinculados = 0;
  std::array<bool,42> usados{};
  for (unsigned j = 0; j < n; ++j) {
    const unsigned i = REX_LOAD_U16(mod+688+512+2*j); // banco 1, 8208D518
    if (i >= nb) continue;
    const auto suf = Sufijo(REX_RAW_ADDR(nombres+32*i));
    for (const auto& h : banco.huesos) if (!h.giro[m.clip-99].empty() && h.sufijo == suf) {
      auto& usado = usados[size_t(&h - banco.huesos.data())];
      if (usado) return orig(ctx,base);
      usado = true;
      mapa[j] = &h;
      ++vinculados;
      break;
    }
  }
  if (vinculados != 28) {
    static thread_local uint32_t aviso = 0;
    if (aviso != mod) {
      aviso = mod;
      REXLOG_WARN("dbz3 nave: pose PAL incompatible, vinculados {}/28, modelo {:08X}",vinculados,mod);
    }
    return orig(ctx,base);
  }
  static thread_local uint32_t plano_pal = 0;
  if (!plano_pal) plano_pal = rex::system::kernel_state()->memory()->SystemHeapAlloc(128*64+32,32);
  if (!plano_pal) return orig(ctx,base);
  std::memcpy(REX_RAW_ADDR(plano_pal),REX_RAW_ADDR(plano),n*64);
  const uint32_t aux = plano_pal + 128*64;
  const float escala = g_pose_nave_cell.load() && REX_LOAD_U32(x+2980) == 0 ? escala_cell.load() : 1.f;
  PPCContext c = ctx;
  for (unsigned j = 0; j < n; ++j) {
    if (!mapa[j]) continue;
    const auto& h = *mapa[j];
    const uint32_t dst = plano_pal + 64*j;
    Muestrear(h.giro[m.clip-99], m.cuadro, [&](const Clave& a, const Clave& b, float u) {
      auto rotar = [&](uint32_t d, const Clave& k) {
        c.r3.u64=d; c.r4.u64=k.giro[0]; c.r5.u64=k.giro[1]; c.r6.u64=k.giro[2];
        DBZ3_CALL2(sub_82090C98, dbz3eu_sub_82090C08)(c,base);
      };
      rotar(dst,a);
      rotar(aux,b);
      c.r3.u64=dst; c.r4.u64=dst; c.r5.u64=aux; c.f1.f64=u;
      DBZ3_CALL2(sub_82091088, dbz3eu_sub_82090FF8)(c,base);
    });
    Muestrear(h.pos[m.clip-99], m.cuadro, [&](const Clave& a, const Clave& b, float u) {
      for (int e = 0; e < 3; ++e) {
        const float v = std::lerp(a.pos[e], b.pos[e], u) * escala;
        *reinterpret_cast<volatile uint32_t*>(REX_RAW_ADDR(dst+16+4*e)) = __builtin_bswap32(std::bit_cast<uint32_t>(v));
      }
    });
  }
  static thread_local int ultimo = -1;
  if (ultimo != m.clip) {
    ultimo = m.clip;
    REXLOG_INFO("dbz3 nave: pose PAL clip={} ticks={} cuadro={:.2f} huesos={} escala={:.4f}",
                m.clip, ticks, m.cuadro, vinculados, escala);
  }
  struct Restaurar {
    volatile uint32_t* puntero;
    uint32_t plano;
    ~Restaurar() { *puntero = __builtin_bswap32(plano); }
  } restaurar{reinterpret_cast<volatile uint32_t*>(REX_RAW_ADDR(mod+1068)),plano};
  *restaurar.puntero = __builtin_bswap32(plano_pal);
  orig(ctx,base);
}
