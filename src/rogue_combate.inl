// Dragon Rogue: el motor de cartas dentro de la pelea y su marcador. Lo prepara ReglasNuevas (g_prep).
namespace nuevo {

float LeeF(uint8_t* base, uint32_t dir) {
  const uint32_t u = REX_LOAD_U32(dir);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
void PonF(uint8_t* base, uint32_t dir, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  REX_STORE_U32(dir, u);
}

// Llega con el candado de modos.cpp puesto: aqui solo g_mm, y nada de modos:: que lo tome.
bool MotorCuadro(uint8_t* base, uint32_t mgr, uint32_t combate, Mod::Reglas* r) {
  if (!Activo()) return false;
  std::lock_guard<std::mutex> lk(g_mm);
  motor::Motor& m = g_vivo.m;
  if (combate != g_vivo_id) {
    g_vivo = g_prep;
    m.Empezar();
    g_vivo_id = combate;
    REXLOG_INFO("dbz3 rogue: motor: combate {}: {} efectos de {} cartas y reliquias, jefe {}", combate, m.efectos.size(),
                g_vivo.nombres.size(), m.jefe.hay ? g_vivo.jefe[0] : "-");
  }
  motor::Lado s[2];
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t x = mgr + 2096 + 8240 * k;
    if (static const bool solo = std::getenv("DBZ3_TEST_ROGUE_AUTO") != nullptr; solo) REX_STORE_U16(x + 5028, 0xFFFF);   // PRUEBA: el ordenador lleva a los dos
    s[k].hp = LeeF(base, x + 6080);
    s[k].hpmax = LeeF(base, x + 6084);
    s[k].ki = LeeF(base, x + 6100);
    s[k].kimax = LeeF(base, x + 6104);
    s[k].accion = REX_LOAD_U16(x + 3244);
    s[k].codigo = int(REX_LOAD_U32(x + 2928) & 0xFFF);
    s[k].forma = int(REX_LOAD_U32(x + 2980));
    s[k].hiper = REX_LOAD_U32(x + 8208) != 0;
  }
  const motor::Lado antes[2] = {s[0], s[1]};
  const int av = m.aviso.cuadro;
  const bool f2 = m.fase2;
  if (PruebaJefes() && m.f > 0) {   // PRUEBA: a los 12 s el jefe baja a media vida y al jugador no le falta vida
    if (m.f == 720) s[1].hp = std::min(s[1].hp, s[1].hpmax * 0.49f);
    if (s[0].hp > 0 && s[0].hp < s[0].hpmax * 0.8f) s[0].hp = m.v[0].hp = s[0].hpmax;
  }
  int hecho = 100, recibido = 100;
  m.Paso(s, &hecho, &recibido);
  bool toca = false;
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t x = mgr + 2096 + 8240 * k;
    if (s[k].hp != antes[k].hp) PonF(base, x + 6080, s[k].hp), toca = true;
    if (s[k].ki != antes[k].ki) PonF(base, x + 6100, s[k].ki), toca = true;
  }
  r->dano_hecho = std::max(1, g_vivo.base.dano_hecho * hecho / 100);
  r->dano_recibido = std::max(1, g_vivo.base.dano_recibido * recibido / 100);
  r->armadura = m.ArmaduraPuesta() ? std::max(g_vivo.base.armadura, m.jefe.armadura[m.fase2 ? 1 : 0]) : g_vivo.base.armadura;
  r->ventana = 0;
  if (m.aviso.cuadro != av && m.aviso.origen < int(g_vivo.nombres.size()))
    REXLOG_INFO("dbz3 rogue: motor: salta {} ({} {})", g_vivo.nombres[size_t(m.aviso.origen)], m.aviso.que, m.aviso.val);
  if (m.fase2 != f2) {
    g_vivo.regla_vista = false;
    REXLOG_INFO("dbz3 rogue: motor: jefe a media vida: cambia de regla");
  }
  if (m.jefe.hay && !g_vivo.regla_vista && (m.regla > 0 || (m.ArmaduraPuesta() && m.cuenta[motor::kGolpe] > 0))) {
    g_vivo.regla_vista = true;
    REXLOG_INFO("dbz3 rogue: motor: combate {}: regla de {} actua (fase {}, armadura {}, trucos {})", combate, g_vivo.jefe[0], m.fase2 ? 2 : 1,
                r->armadura, m.regla);
  }
  if (m.f % 600 == 0)
    REXLOG_INFO("dbz3 rogue: motor: {} s: vida {:.0f}/{:.0f}, dano {} %, recibido {} %, escudo {:.0f}, armadura {}, jugadas: golpe {} racha {} "
                "tecnica {} tele {} esquiva {} bloqueo {} rush {} forma {}",
                m.f / 60, s[0].hp, s[1].hp, r->dano_hecho, r->dano_recibido, m.v[0].escudo, r->armadura, m.cuenta[motor::kGolpe],
                m.cuenta[motor::kRacha], m.cuenta[motor::kTecnica], m.cuenta[motor::kTele], m.cuenta[motor::kEsquiva],
                m.cuenta[motor::kBloqueo], m.cuenta[motor::kRush], m.cuenta[motor::kForma]);
  return toca;
}

std::string EfectoCorto(int que, int val) {
  const std::string n = Num(val);
  switch (que) {
    case motor::kKi: return "+" + n + " % Ki";
    case motor::kKiRival: return "-" + n + L7(" % Ki rival", "% rival Ki", " % Ki rival", " % Gegner-Ki", "% Ki rivale", "% Ki rival", "% 敵の気");
    case motor::kVida: return "+" + n + L7(" % vida", "% health", " % vie", " % Leben", "% vita", "% vida", "% HP");
    case motor::kFuria:
    case motor::kFuerza: return "+" + n + L7(" % daño", "% damage", " % dégâts", " % Schaden", "% danni", "% dano", "% 攻撃");
    case motor::kGuardia:
    case motor::kAguante: return "-" + n + L7(" % daño recibido", "% damage taken", " % dégâts subis", " % erlittener Schaden", "% danni subiti",
                                              "% dano recebido", "% 被ダメージ");
    case motor::kEscudo: return std::string(L7("Escudo +", "Shield +", "Bouclier +", "Schild +", "Scudo +", "Escudo +", "盾 +")) + n;
    case motor::kRobo: return L7("robas vida", "life steal", "vol de vie", "Lebensraub", "rubi vita", "rouba vida", "HP吸収");
    case motor::kDano: return "-" + n + L7(" vida rival", " rival health", " vie du rival", " Gegner-Leben", " vita rivale", " vida do rival", " 敵HP");
    default: return L7("¡guardia rota!", "guard broken!", "garde brisée !", "Deckung gebrochen!", "guardia rotta!", "guarda quebrada!", "ガード崩し！");
  }
}
const char* JugadaNombre(int suc) {
  switch (suc) {
    case motor::kRush: return "Dragon Rush";
    case motor::kTele: return L7("teletransporte", "teleport", "téléportation", "Teleport", "teletrasporto", "teletransporte", "瞬間移動");
    case motor::kBloqueo: return L7("bloquea", "block", "bloque", "blocken", "para", "bloqueie", "ガード");
    case motor::kEsquiva: return L7("esquiva", "dodge", "esquive", "ausweichen", "schiva", "esquive", "回避");
    case motor::kTecnica: return L7("lanza una técnica", "use a technique", "lance une technique", "setze eine Technik ein", "usa una tecnica",
                                    "use uma técnica", "技を使う");
    case motor::kRacha: return L7("5 golpes seguidos", "5 hits in a row", "5 coups de suite", "5 Treffer in Folge", "5 colpi di fila",
                                  "5 golpes seguidos", "5連続ヒット");
    default: return "";
  }
}

std::string PisoHud() {
  if (!Activo()) return {};
  std::lock_guard<std::mutex> lk(g_mm);
  return g_prep.piso;
}

// Pegado al borde izquierdo de la imagen, en espejo del distintivo del piso: lejos de los luchadores.
bool HudCombate(ImDrawList* dl, const S::Area& a, float) {
  const float y = 835, x0 = S::GuestImage(ImGui::GetIO()).p0.x + 36 * a.s;
  auto izq = [&](float yy, float z, const std::string& s, bool vivo, float hueco) {
    S::MenuTextB3(dl, ImVec2(x0 + hueco + std::min(AnchoN(z, s), 640 * a.s) * 0.5f, a.At(0, yy).y), z, s.c_str(), vivo, false, 640 * a.s);
  };
  if (!Activo()) return false;
  std::lock_guard<std::mutex> lk(g_mm);
  const motor::Motor& m = g_vivo.m;
  if (m.f <= 0) return true;   // nada encima de los luchadores: el piso y las reglas ya se han leido en el aviso
  if (m.jefe.hay && m.jefe.armadura[m.fase2 ? 1 : 0] > 0) {   // la jugada que lo abre, siempre a la vista
    const bool on = m.ArmaduraPuesta();
    const std::string s = on ? std::string(L7("Armadura", "Armor", "Armure", "Panzerung", "Armatura", "Armadura", "アーマー")) + ":  " +
                                   JugadaNombre(m.jefe.abre[m.fase2 ? 1 : 0])
                             : std::string(L7("¡Ahora!", "Now!", "Maintenant !", "Jetzt!", "Ora!", "Agora!", "今だ！"));
    izq(y - 76, 28 * a.s, s, !on, 0);
  }
  const int t = m.f - m.aviso.cuadro;
  if (m.aviso.origen >= 0 && m.aviso.origen < int(g_vivo.nombres.size()) && t < 110) {   // la carta que acaba de saltar
    const std::string s = g_vivo.nombres[size_t(m.aviso.origen)] + "   " + EfectoCorto(m.aviso.que, m.aviso.val);
    const float z = (t < 12 ? 34 - t * 0.5f : 28) * a.s;
    izq(y - 38, z, s, true, 48 * a.s);
    if (size_t(m.aviso.origen) < g_vivo.cats.size())
      EmblemaN(dl, ImVec2(x0 + 20 * a.s, a.At(0, y - 38).y), 21 * a.s, g_vivo.cats[size_t(m.aviso.origen)], g_vivo.efes[size_t(m.aviso.origen)]);
  }
  std::string s;
  auto mas = [&s](const std::string& x) { s += (s.empty() ? "" : "   ") + x; };
  if (m.v[0].escudo >= 1) mas(std::string(L7("Escudo ", "Shield ", "Bouclier ", "Schild ", "Scudo ", "Escudo ", "盾 ")) + Num(int(m.v[0].escudo)));
  if (m.suma_fuerza > 0) mas(EfectoCorto(motor::kFuerza, m.suma_fuerza));
  if (m.suma_aguante > 0) mas(EfectoCorto(motor::kAguante, m.suma_aguante));
  if (!s.empty()) izq(y, 26 * a.s, s, false, 0);
  return true;
}

}  // namespace nuevo
