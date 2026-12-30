// dbz3 - Modo Heroe: cinco retos por maestro (dbz3_heroe_retos, encendido de serie). Se incluye en heroe.cpp (namespace
// dbz3::heroe, tras heroe_recompensas.inl). Tabla y reglas en heroe_retos.h; el progreso va en la ficha (cac.toml `retos`).
// Apagado: ni mide, ni evalua, ni cambia la pantalla, y el progreso guardado se conserva tal cual.
REXCVAR_DEFINE_BOOL(dbz3_heroe_retos, true, "DBZ3/Mods",
                    "Hero Mode (BETA): five extra challenges per master, each with its own reward");
bool RetosOn() { return REXCVAR_GET(dbz3_heroe_retos); }
static_assert(retos::kMaestros == kNumMaestros && retos::kTotal == dbz3::cac::kNumRetos);

static std::mutex g_medidor_mu;   // mide el hilo del juego; cobra el que cierre el combate (juego en DU, HUD en Empezar)
static retos::Medidor g_medidor;

// modos.cpp LabCuadro: cada cuadro de pelea de cualquier combate. `combo`: el mejor del jugador que ya lleva el laboratorio.
void RetosCuadro(uint8_t* base, uint32_t mgr, uint32_t combate, int combo) {
  if (!RetosOn()) return;
  const auto f = [&](uint32_t a) { return std::bit_cast<float>(Be32(base + a)); };
  const uint32_t x = mgr + 2096, y = x + 8240;
  retos::Cuadro c;
  c.id = int(Be32(base + x + 7420)), c.accion = int(Be32(base + x + 3244) >> 16);
  c.codigo = int(Be32(base + x + 2928) & 0xFFF), c.codigo_rival = int(Be32(base + y + 2928) & 0xFFF);
  c.vida = f(x + 6080), c.vida_max = f(x + 6084), c.ki = f(x + 6100), c.combo = combo;
  std::lock_guard<std::mutex> lk(g_medidor_mu);
  g_medidor.Paso(combate, c);
}

// Antes de sumar entrenamiento: una ficha anterior a los retos parte de lo que ya entreno.
void RetosLista() {
  if (!RetosOn()) return;
  std::array<int, kNumMaestros> e;
  for (int i = 0; i < kNumMaestros; ++i) e[size_t(i)] = (g_maestros >> i) & 1 ? 100 : g_entreno[i];
  retos::Preparar(g_retos, e, kEntrenoPorCombate);
}

// Combate ganado con el maestro `m` (indice de kEstilos). Tras EvaluarRecompensas y antes de guardar la ficha: progreso y
// premios van en la misma escritura, y si falla, ImportarProgreso devuelve los dos.
void EvaluarRetos(int m) {
  if (!RetosOn() || m < 0 || m >= kNumMaestros) return;
  RetosLista();
  retos::Medida x;
  {
    std::lock_guard<std::mutex> lk(g_medidor_mu);
    x = g_medidor.Tomar();
  }
  REXLOG_INFO("dbz3 heroe: reto medido: maestro {}, {} cuadros, vida {:.0f}% (minima {:.0f}%), combo {}, tecnicas {}, contras {}, agarres {}",
              kEstilos[m].id, x.cuadros, x.vida_fin, x.vida_min, x.combo, x.tecnicas, x.contras, x.agarres);
  for (int k = 0; k < retos::kPorMaestro; ++k) {
    const retos::Reto& r = retos::kRetos[m][k];
    const int i = m * retos::kPorMaestro + k;
    if (!retos::Avanzar(r, x, g_retos[size_t(i)])) continue;
    g_ph += r.ph;
    if (g_cobro_du.pendiente) g_cobro_du.zenie += r.zenie;
    else if (r.zenie) dbz3::rpg::Premio(r.zenie);
    g_aviso_premios.push_back({"reto_" + std::to_string(i), false});
    REXLOG_INFO("dbz3 heroe: RETO {} del maestro {} cumplido: +{} PH, +{} Zenie, {} {}", k + 1, kEstilos[m].id, r.ph, r.zenie, r.cosa, r.color);
  }
}

static std::string TextoReto(const retos::Reto& r) {
  using enum retos::Tipo;
  const char* s = "";
  switch (r.tipo) {
    case kVictorias: return L("Gana combates con este maestro", "Win fights with this master", "Gagne des combats avec ce maître",
                              "Gewinne Kämpfe mit diesem Meister", "Vinci incontri con questo maestro");
    case kSinTecnicas: return L("Gana sin usar técnicas de ki", "Win without ki techniques", "Gagne sans techniques de ki",
                                "Gewinne ohne Ki-Techniken", "Vinci senza tecniche di ki");
    case kVida: s = L("Gana con el %d %% de vida o más", "Win with %d%% health or more", "Gagne avec %d %% de vie ou plus",
                      "Gewinne mit mindestens %d %% Leben", "Vinci con almeno il %d %% di vita"); break;
    case kTiempo: s = L("Gana en %d segundos o menos", "Win in %d seconds or less", "Gagne en %d secondes ou moins",
                        "Gewinne in höchstens %d Sekunden", "Vinci in %d secondi o meno"); break;
    case kCombo: s = L("Haz un combo de %d golpes y gana", "Land a %d-hit combo and win", "Fais un combo de %d coups et gagne",
                       "Lande eine %d-Treffer-Combo und gewinne", "Fai una combo da %d colpi e vinci"); break;
    case kTecnicas: s = L("Usa %d técnicas de ki y gana", "Use %d ki techniques and win", "Utilise %d techniques de ki et gagne",
                          "Setze %d Ki-Techniken ein und gewinne", "Usa %d tecniche di ki e vinci"); break;
    case kContras: s = L("Contraataques con teletransporte: %d, y gana", "Teleport counters: %d, then win", "Contres par téléportation : %d, puis gagne",
                         "Teleport-Konter: %d, dann gewinne", "Contrattacchi con teletrasporto: %d, poi vinci"); break;
    case kAgarres: s = L("Agarres al rival: %d, y gana", "Throws: %d, then win", "Projections : %d, puis gagne", "Würfe: %d, dann gewinne",
                         "Prese: %d, poi vinci"); break;
    case kRemontada: s = L("Baja al %d %% de vida y gana", "Drop to %d%% health and win", "Descends à %d %% de vie et gagne",
                           "Falle auf %d %% Leben und gewinne", "Scendi al %d %% di vita e vinci"); break;
  }
  char b[128];
  std::snprintf(b, sizeof b, s, r.valor);
  return b;
}
static std::string PremioReto(const retos::Reto& r) {
  if (r.ph) return "+" + std::to_string(r.ph) + " PH";
  if (r.zenie) return "+" + std::to_string(r.zenie) + " Zenie";
  return std::string(r.cosa == std::string("aura") ? T::T("Aura: ", "Aura: ") : T::T("Ki: ", "Ki: ")) + NombreDeColor(r.color);
}
std::vector<InfoReto> Retos(int i) {
  std::vector<InfoReto> v;
  if (!RetosOn() || i < 0 || i >= kNumMaestros) return v;
  RetosLista();
  for (int k = 0; k < retos::kPorMaestro; ++k) {
    const retos::Reto& r = retos::kRetos[i][k];
    v.push_back({TextoReto(r), PremioReto(r), g_retos[size_t(i * retos::kPorMaestro + k)], r.veces});
  }
  return v;
}
// "reto_N" de g_aviso_premios para el resultado del combate (PremiosAviso).
static InfoPremio AvisoReto(const std::string& id) {
  const int n = std::clamp(std::atoi(id.c_str() + 5), 0, retos::kTotal - 1);
  const retos::Reto& r = retos::kRetos[n / retos::kPorMaestro][n % retos::kPorMaestro];
  InfoPremio p;
  p.id = id, p.tipo = "reto", p.nombre = PremioReto(r), p.condicion = TextoReto(r);
  p.cara = kEstilos[n / retos::kPorMaestro].id, p.conseguido = true;
  return p;
}
// Los colores ganados se eligen en las filas Aura y Ki, como los de desbloqueos.toml. Se derivan del progreso: no ocupan
// ninguno de los 128 desbloqueos de la ficha.
static void ColoresDeRetos(std::vector<InfoDesbloqueo>& v) {
  if (!RetosOn()) return;
  RetosLista();
  for (int i = 0; i < retos::kTotal; ++i)
    if (const retos::Reto& r = retos::kRetos[i / retos::kPorMaestro][i % retos::kPorMaestro]; *r.cosa)
      v.push_back({"reto_" + std::to_string(i), r.cosa, PremioReto(r), r.color, 0, g_retos[size_t(i)] >= r.veces});
}
