// dbz3 - Modo Heroe: progreso y premios de los puntos del mapa. Se incluye en heroe.cpp (namespace dbz3::heroe), tras
// heroe_retos.inl. El progreso son cadenas "pts_<bloque>_<32 hex>" de la ficha (cac.toml `desbloqueos`): 32 puntos por cadena.
// Con dbz3_heroe_puntos apagado nadie llama aqui y las cadenas se conservan. Quien llama tiene el candado de rpg.cpp.
namespace puntos {
static std::string Prefijo(int bloque) {
  char b[16];
  std::snprintf(b, sizeof b, "pts_%02d_", bloque);
  return b;
}
Vista Ver() {
  Vista v;
  v.nivel = Nivel();
  for (int b = 0; b * 32 < kMax; ++b) {
    const std::string pre = Prefijo(b);
    for (const std::string& s : g_desbloqueos)
      if (s.rfind(pre, 0) == 0 && s.size() == pre.size() + 32)
        for (int i = 0; i < 32 && b * 32 + i < kMax; ++i) {
          const char c = s[pre.size() + size_t(i)];
          v.estado[size_t(b * 32 + i + 1)] = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0;
        }
  }
  return v;
}
static void Anotar(int n, int estado) {
  if (n < 1 || n > kMax) return;
  const std::string pre = Prefijo((n - 1) / 32);
  auto it = std::find_if(g_desbloqueos.begin(), g_desbloqueos.end(), [&](const std::string& s) { return s.rfind(pre, 0) == 0 && s.size() == pre.size() + 32; });
  if (it == g_desbloqueos.end()) it = g_desbloqueos.insert(g_desbloqueos.end(), pre + std::string(32, '0'));
  (*it)[pre.size() + size_t((n - 1) % 32)] = "0123456789abcdef"[std::clamp(estado, 0, 15)];
}
// `rival` >= 0: combate ganado (cuenta para lo que se abre venciendo a alguien).
void Cobrar(int n, int estado, const Premio& p, int rival, int forma) {
  PremiosAvisoVaciar();
  Anotar(n, estado);
  g_exp += p.exp, g_ph += p.ph;
  if (p.entreno > 0 && p.maestro >= 0 && p.maestro < kNumMaestros) {
    g_entreno[p.maestro] = std::min(100, g_entreno[p.maestro] + p.entreno);
    if (g_entreno[p.maestro] >= 100) g_maestros |= 1 << p.maestro;
  }
  if (!p.desbloqueo.empty() && !TieneDesbloqueo(p.desbloqueo)) {
    g_desbloqueos.push_back(p.desbloqueo);
    g_aviso_premios.push_back({p.desbloqueo, false});
  }
  if (rival >= 0) {
    ComprobarDesbloqueos(rival, forma);
    EvaluarRecompensas(-1, rival, forma);
  }
  REXLOG_INFO("dbz3 heroe: PUNTO {} estado {}: exp +{}, PH +{}, Zenie +{}, maestro {} +{}%, desbloqueo '{}'", n, estado, p.exp, p.ph, p.zenie,
              p.maestro, p.entreno, p.desbloqueo);
}
// El combate que se acaba de ganar, ¿cumple el objetivo? Consume la medida del combate.
bool Cumple(int tipo, int valor) {
  if (tipo < 0) return true;
  retos::Medida x;
  { std::lock_guard<std::mutex> lk(g_medidor_mu); x = g_medidor.Tomar(); }
  const bool si = retos::Cumple({retos::Tipo(tipo), valor, 1, 0, 0, "", ""}, x);
  REXLOG_INFO("dbz3 heroe: objetivo del punto (tipo {}, {}): {} ({} cuadros, vida {:.0f}%, minima {:.0f}%, combo {}, tecnicas {}, contras {}, agarres {})", tipo,
              valor, si ? "cumplido" : "NO cumplido", x.cuadros, x.vida_fin, x.vida_min, x.combo, x.tecnicas, x.contras, x.agarres);
  return si;
}
std::string TextoObjetivo(int tipo, int valor) {
  return tipo < 0 ? std::string() : TextoReto({retos::Tipo(tipo), valor, 1, 0, 0, "", ""});
}
std::string NombreDesbloqueo(const std::string& id) {
  for (const Recompensa& r : TablaRecompensas())
    if (r.id == id) return T::T(r.nombre_es.c_str(), r.nombre_en.c_str());
  for (const Desbloqueo& d : TablaDesbloqueos())
    if (d.id == id) return T::T(d.nombre_es.c_str(), d.nombre_en.c_str());
  return id;
}
}  // namespace puntos
