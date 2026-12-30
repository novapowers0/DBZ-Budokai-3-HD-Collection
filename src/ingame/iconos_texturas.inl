// Los botones de Xbox pintados dentro de las texturas del juego, en version PlayStation o Nintendo (en esta
// solo las caras, que cambian de letra). Se componen una vez a partir de los archivos del propio jugador (que
// no se tocan), en su carpeta de datos, y se anaden a la lista de packs de texturas solo mientras toca ese
// mando; el plugin los cambia sin reiniciar.
// Se incluye desde game_style.cpp.

static std::atomic<int> g_pack[2]{};   // [PlayStation, Nintendo]: 0 sin hacer, 1 haciendose, 2 hecho, 3 sin texturas

static std::string Utf8(const std::filesystem::path& p) {
  const auto u = p.u8string();
  return std::string(u.begin(), u.end());
}

static void ComponerTexturas(const std::filesystem::path& juego, const std::filesystem::path& dir, bool nintendo) {
  namespace ic = dbz3::iconos;
  std::atomic<int>& estado = g_pack[nintendo];
  const std::string marca = "2 " + std::to_string(std::size(ic::kTexturasBoton)) + " " + Utf8(juego.filename());   // subir al cambiar el dibujo
  std::error_code ec;
  std::string hecha;
  std::getline(std::ifstream(dir / "version.txt"), hecha);
  if (hecha == marca) { estado = 2; return; }
  std::filesystem::create_directories(dir, ec);
  std::unordered_set<uint64_t> listas;
  bool hay_juego = false;
  for (auto it = std::filesystem::directory_iterator(juego, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    const std::string nombre = Utf8(it->path().filename());
    if (!nombre.starts_with("data_") || !nombre.ends_with(".afs")) continue;
    hay_juego = true;
    for (const int n : ic::kEntradasBoton) {
      const std::vector<uint8_t> banco = native_ui::LeerEntrada(it->path(), n);
      native_ui::RecorrerDds(banco, [&](uint64_t huella, std::span<const uint8_t> dds) {
        const auto* fin = std::end(ic::kTexturasBoton);
        const auto* t = std::lower_bound(std::begin(ic::kTexturasBoton), fin, huella,
                                         [](const ic::TexturaBoton& a, uint64_t h) { return a.huella < h; });
        native_ui::Image im;
        if (t == fin || t->huella != huella) return;
        std::vector<ic::ZonaBoton> zonas(ic::kZonasBoton + t->primera, ic::kZonasBoton + t->primera + t->n);
        if (nintendo)
          std::erase_if(zonas, [](const ic::ZonaBoton& z) {
            const std::string_view s = z.tipo;
            return !(s == "A" || s == "B" || s == "X" || s == "Y" || s.starts_with("OVAL"));
          });
        if (zonas.empty() || !listas.insert(huella).second || !native_ui::DecodificarDds(dds, im)) return;
        // las barras de ayuda (cientos) al tamano original: al doble serian 150 MB en disco
        const bool frase = std::string_view(ic::kZonasBoton[t->primera].tipo) == "PALABRA";   // pagina de texto, ya grande
        const int k = frase || (im.h == 64 && im.w >= 512) ? 1 : 2;
        const auto bytes = ic::Dds(ic::Sustituir(im.rgba.data(), im.w, im.h, zonas.data(), int(zonas.size()), k, nintendo));
        char archivo[64];
        std::snprintf(archivo, sizeof(archivo), "%016llX_%dx%d_ps.dds", static_cast<unsigned long long>(huella), im.w, im.h);
        std::ofstream((dir / archivo), std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
      });
    }
  }
  if (!hay_juego) { estado = 0; return; }   // lanzador sin carpeta del juego todavia: se vuelve a mirar
  REXLOG_INFO("dbz3 iconos: {} de {} texturas con botones de {}", listas.size(), std::size(ic::kTexturasBoton),
              nintendo ? "Nintendo" : "PlayStation");
  if (listas.empty()) { estado = 3; return; }
  std::ofstream(dir / "version.txt") << marca << "\n";
  estado = 2;
}

// Cada fotograma (barato): compone la primera vez que toca ese mando y pone o quita su carpeta.
static void SincronizarTexturas(const std::string& mando) {
  static std::string puesta;
  static std::filesystem::path dir[2];
  static double mirar = 0.0;
  const int v = mando == "playstation" ? 0 : mando == "switch" ? 1 : -1;
  if (v >= 0 && g_pack[v] == 0 && ImGui::GetTime() >= mirar) {
    mirar = ImGui::GetTime() + 2.0;
    const std::filesystem::path raiz = dbz3::HostDataRoot();
    if (raiz.empty()) return;
    dir[v] = dbz3::settings::UserDataRoot() / (v ? "iconos_nintendo" : "iconos_playstation");
    g_pack[v] = 1;
    std::thread(ComponerTexturas, raiz / (dbz3::settings::Region() == "eu" ? "eu" : "us"), dir[v], v == 1).detach();
  }
  const std::string poner = v >= 0 && g_pack[v] == 2 ? Utf8(dir[v]) : std::string();
  if (poner == puesta) return;
  puesta = poner;
  dbz3::settings::SetPackIconos(poner);
}
