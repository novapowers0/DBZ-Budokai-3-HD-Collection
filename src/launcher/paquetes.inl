// Paquetes aparte: los personajes de Heroes y los recursos de Another Road. Se incluye al final de novas_mods.cpp.
// Un catalogo (paquetes.toml, tools/novas_mods.py paquetes) con un archivo por personaje: «todos», «por saga» y «a la
// carta» son selecciones de el. Aqui solo se descarga; comprobar, colocar y quitar lo hace mod center hd/paquetes.py.
// Prueba: DBZ3_TEST_PAQUETES_URL = catalogo servido en este PC (http://127.0.0.1:puerto/paquetes.toml).

namespace dbz3::launcher {
namespace {

std::mutex g_paq_mu;
std::shared_ptr<const PaquetesCatalogo> g_paq_cat = std::make_shared<PaquetesCatalogo>();
PaquetesEstado g_paq;                       // con g_paq_mu
std::atomic<bool> g_paq_busy{false}, g_paq_cancelar{false}, g_paq_leyendo{false}, g_paq_leido{false};
std::atomic<int> g_paq_gen{1};
std::atomic<NovaState> g_paq_estado{NovaState::kLoading};
std::atomic<bool> g_ar_pedido{false};
std::function<void()> g_abrir_launcher;

std::string PaqUrlCatalogo() {
  if (const char* t = std::getenv("DBZ3_TEST_PAQUETES_URL"); t && std::string(t).rfind("http://127.0.0.1:", 0) == 0) return t;
  return NovaContentsUrl("paquetes.toml");
}
fs::path PaqTmp() { return ExeDir() / "novas_tmp"; }
fs::path PaqToml() { return PaqTmp() / "paquetes.toml"; }
fs::path PaqGuion() { return ExeDir() / "mod center hd" / "paquetes.py"; }

bool PaqId(const std::string& s) {
  return !s.empty() && s.size() <= 64 &&
         std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(uint8_t(c)) || c == '_' || c == '-'; });
}

// Los [[paquete]] de un catalogo. Falso = alguno no vale.
bool PaqTabla(const toml::table& t, std::vector<Paquete>& out) {
  if (const toml::array* a = t["paquete"].as_array())
    for (const toml::node& n : *a) {
      const toml::table* e = n.as_table();
      if (!e) continue;
      Paquete p;
      p.id = (*e)["id"].value_or(std::string());
      p.nombre = (*e)["nombre"].value_or(p.id);
      p.saga = (*e)["saga"].value_or(std::string());
      p.asset = (*e)["asset"].value_or(0LL);
      p.size = (*e)["size"].value_or(0LL);
      p.instalado = (*e)["instalado"].value_or(0LL);
      p.sha256 = (*e)["sha256"].value_or(std::string());
      if (std::any_of(out.begin(), out.end(), [&](const Paquete& other) { return p.id == other.id; }) ||
          !PaqId(p.id) || p.size <= 0 || p.instalado <= 0 || p.sha256.size() != 64 ||
          p.sha256.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
      out.push_back(std::move(p));
    }
  return true;
}

bool PaqLeer() {
  std::error_code ec;
  fs::create_directories(PaqTmp(), ec);
  const std::string url = PaqUrlCatalogo();
  const fs::path f = PaqTmp() / "paquetes_nuevo.toml";
  fs::remove(f, ec);
  if (HttpDownloadReanudable(url, GitHubHeaders(url, "application/vnd.github.raw"), f, nullptr) <= 0) return false;
  auto cat = std::make_shared<PaquetesCatalogo>();
  try {
    const toml::table t = toml::parse_file(rex::path_to_utf8(f));
    if (const toml::array* a = t["saga"].as_array())
      for (const toml::node& n : *a)
        if (const toml::table* e = n.as_table())
          cat->sagas.push_back({(*e)["id"].value_or(std::string()), (*e)["es"].value_or(std::string()), (*e)["en"].value_or(std::string())});
    if (!PaqTabla(t, cat->paquetes)) return false;
  } catch (const std::exception& ex) {
    REXLOG_WARN("dbz3 paquetes: catalogo ilegible ({})", ex.what());
    return false;
  }
  if (cat->paquetes.empty()) return false;
  fs::rename(f, PaqToml(), ec);
  if (ec) return false;
  std::lock_guard<std::mutex> lock(g_paq_mu);
  g_paq_cat = std::move(cat);
  return true;
}

// Apunta por que fallo (el catalogo What-If lo dice con sus textos) y devuelve la frase del launcher.
std::string PaqFallo(const char* codigo, std::string frase, long long mb = 0) {
  std::lock_guard<std::mutex> lock(g_paq_mu);
  g_paq.codigo = codigo, g_paq.pide = mb;
  return frase;
}
std::string PaqDanado() {
  return PaqFallo("danado", i18n::T("el paquete está dañado y no se ha instalado", "the package is damaged and was not installed"));
}

// Codigo de paquetes.py (@error) -> frase para el jugador.
std::string PaqError(const std::string& linea) {
  std::istringstream in(linea);
  std::string e, cod, det;
  in >> e >> cod;
  std::getline(in >> std::ws, det);
  REXLOG_WARN("dbz3 paquetes: {} {}", cod, det);
  if (cod == "espacio") {
    const bool mb = !det.empty() && det.size() < 12 && det.find_first_not_of("0123456789") == std::string::npos;
    return PaqFallo("espacio", i18n::T("no hay espacio libre suficiente en el disco", "not enough free disk space") +
                                   (mb ? " (" + det + " MB)" : std::string()), mb ? std::stoll(det) : 0);
  }
  if (cod == "ocupado") return PaqFallo("ocupado", i18n::T("hay archivos en uso; cierra el juego y prueba otra vez", "some files are in use; close the game and try again"));
  if (cod == "duplicado") return PaqFallo("duplicado", i18n::T("hay dos copias del mod. Revisa las carpetas activa y .disabled", "two copies of the mod exist. Check the active and .disabled folders"));
  if (cod == "estado") return PaqFallo("estado", i18n::T("no se pudo leer mods/paquetes_instalados.json. Revisa el archivo antes de continuar", "cannot read mods/paquetes_instalados.json. Check the file before continuing"));
  if (cod == "disco") return PaqFallo("disco", i18n::T("no se pudo escribir en el disco", "could not write to the disk"));
  if (cod == "danado" || cod == "ruta" || cod == "enlace" || cod == "catalogo") return PaqDanado();
  return PaqFallo("otro", i18n::T("no se pudo instalar", "could not be installed"));
}

// Lanza paquetes.py. "" = bien.
std::string PaqGuionCorre(std::vector<std::string> args) {
  std::string error;
  args.insert(args.begin() + 1, {"--juego", rex::path_to_utf8(ExeDir())});
  const int rc = EjecutarGuion(PaqGuion(), args, [&](const std::string& l) {
    if (l.rfind("@error", 0) == 0) {
      error = PaqError(l);
    } else if (l.rfind("@progreso ", 0) == 0) {
      int k = 0, n = 0, usado = 0;
      if (std::sscanf(l.c_str(), "@progreso %d/%d %n", &k, &n, &usado) >= 2) {
        std::lock_guard<std::mutex> lock(g_paq_mu);
        g_paq.k = k, g_paq.n = n;
        g_paq.paso = usado > 0 && size_t(usado) < l.size() ? l.substr(size_t(usado)) : std::string();
      }
    } else if (l.rfind("@", 0) == 0) {
      ++g_paq_gen;
    } else if (!l.empty()) {
      REXLOG_WARN("dbz3 paquetes: {}", l);
    }
  }, &g_paq_cancelar);
  if (rc != 0 && error.empty() && !g_paq_cancelar) {
    REXLOG_WARN("dbz3 paquetes: el guion acabo con {}", rc);
    error = PaqFallo("otro", i18n::T("no se pudo instalar (falta la carpeta python del juego)", "could not be installed (the game's python folder is missing)"));
  }
  return error;
}

void PaqTrabajo(bool another_road, std::function<std::string()> hacer, bool conversion = false) {
  if (g_paq_busy.exchange(true)) return;
  g_paq_cancelar = false;
  {
    std::lock_guard<std::mutex> lock(g_paq_mu);
    g_paq = {};
    g_paq.another_road = another_road;
    g_paq.conversion = conversion;
  }
  std::thread([hacer = std::move(hacer)] {
    std::string error;
    try {
      error = hacer();
    } catch (const std::exception& ex) {
      error = ex.what();
    }
    {
      std::lock_guard<std::mutex> lock(g_paq_mu);
      g_paq.ok = error.empty() && !g_paq_cancelar;
      g_paq.mensaje = g_paq_cancelar ? i18n::T("Cancelado. Lo ya instalado se queda; al repetir seguirá por donde iba.",
                                               "Cancelled. What was installed stays; next time it carries on from there.")
                      : error.empty() && g_paq.another_road
                          ? i18n::T("Hecho. Another Road ya funciona desde el menú del juego.", "Done. Another Road now works from the game menu.")
                      : error.empty() ? i18n::T("Hecho. Se aplica al pulsar JUGAR.", "Done. It applies when you press PLAY.")
                                      : error;
      REXLOG_INFO("dbz3 paquetes: fin: {}", g_paq_cancelar ? "cancelado" : error.empty() ? "ok" : error);
    }
    ++g_paq_gen;
    g_paq_busy = false;
  }).detach();
}

// Baja un paquete (sigue el trozo que hubiera) y lo instala. "" = bien.
// `origen`: direccion o carpeta de este PC donde estan los <id>.tar.xz; `toml`: el catalogo, para paquetes.py.
std::string PaqBajaEInstala(const Paquete& p, long long base, const std::string& origen, const fs::path& toml) {
  const std::string url = p.asset > 0 ? NovaAssetUrl(p.asset) : origen + "/" + p.id + ".tar.xz";
  const fs::path parte = PaqTmp() / (p.id + "_" + p.sha256.substr(0, 8) + ".parte");   // la huella: un trozo viejo no se mezcla
  std::error_code ec;
  const auto tam = [&] { std::error_code e; const auto n = fs::file_size(parte, e); return e ? 0LL : (long long)n; };
  for (int intento = 0;; ++intento) {
    if (tam() > p.size) fs::remove(parte, ec);
    long long n = tam();
    bool entero = false;   // bajo hasta el final: si no mide lo que dice el catalogo, no es una descarga cortada
    for (long long antes = -1; n != p.size && n > antes && !g_paq_cancelar;) {   // mientras avance, sigue por donde iba
      antes = n;
      if (!VhdUrlValida(url)) {   // carpeta de este PC; una ruta suelta cuelga de la del juego
        fs::copy_file(ExeDir() / fs::u8path(url), parte, fs::copy_options::overwrite_existing, ec);
        entero = !ec;
        n = tam();
        break;
      }
      entero = HttpDownloadReanudable(url, GitHubHeaders(url, "application/octet-stream"), parte, [&](long long b) {
        std::lock_guard<std::mutex> lock(g_paq_mu);
        g_paq.hecho = base + b;
      }, &g_paq_cancelar) >= 0;
      n = tam();
    }
    if (g_paq_cancelar) return {};
    if (n != p.size && !entero) return PaqFallo("red", i18n::T("descarga cortada; pulsa otra vez y seguirá por donde iba", "download interrupted; press again and it will carry on"));
    if (n == p.size && Sha256NovasFile(parte) == p.sha256) break;
    fs::remove(parte, ec);
    if (intento) return PaqDanado();
  }
  {
    std::lock_guard<std::mutex> lock(g_paq_mu);
    g_paq.hecho = base + p.size;
  }
  const std::string error = PaqGuionCorre({"instalar", "--catalogo", rex::path_to_utf8(toml), "--id", p.id,
                                           "--archivo", rex::path_to_utf8(parte)});
  if (error.empty() && !g_paq_cancelar) fs::remove(parte, ec);
  return error;
}

std::string PaqInstalaLista(const std::vector<Paquete>& lista, const std::string& origen, const fs::path& toml) {
  long long total = 0, disco = 0, mayor = 0;
  for (const Paquete& p : lista) total += p.size, disco += PaqueteEnDisco(p), mayor = std::max(mayor, p.size + p.instalado);
  std::error_code ec;
  fs::create_directories(PaqTmp(), ec);
  const fs::space_info sp = fs::space(ExeDir(), ec);
  if (const long long pide = disco + mayor + (256LL << 20); !ec && (long long)sp.available < pide)
    return PaqFallo("espacio", i18n::T("no hay espacio libre suficiente en el disco", "not enough free disk space") + (" (" + std::to_string(pide >> 20) + " MB)"), pide >> 20);
  long long base = 0;
  for (size_t i = 0; i < lista.size() && !g_paq_cancelar; ++i) {
    {
      std::lock_guard<std::mutex> lock(g_paq_mu);
      g_paq.k = int(i), g_paq.n = int(lista.size()), g_paq.total = total, g_paq.hecho = base, g_paq.paso = lista[i].nombre;
    }
    if (std::string e = PaqBajaEInstala(lista[i], base, origen, toml); !e.empty()) return lista[i].nombre + ": " + e;
    base += lista[i].size;
  }
  return {};
}

fs::path DescargasToml() { return ExeDir() / "mod center hd" / "campanas" / "descargas.toml"; }
struct DescargaHistoria {
  std::string origen;
  fs::path catalogo;
  std::vector<Paquete> paquetes;
};

std::vector<Paquete> ElegirPaquetes(const std::vector<Paquete>& catalogo, const std::vector<std::string>& ids) {
  std::vector<Paquete> lista;
  for (const auto& id : ids) {
    if (std::any_of(lista.begin(), lista.end(), [&](const Paquete& p) { return p.id == id; })) continue;
    const auto it = std::find_if(catalogo.begin(), catalogo.end(), [&](const Paquete& p) { return p.id == id; });
    if (it == catalogo.end()) return {};
    lista.push_back(*it);
  }
  return lista;
}

DescargaHistoria DescargasLocales(const std::vector<std::string>& ids) {
  std::vector<Paquete> todos;
  std::string origen;
  std::error_code ec;
  if (ids.empty() || !fs::is_regular_file(DescargasToml(), ec)) return {};
  try {
    const toml::table t = toml::parse_file(rex::path_to_utf8(DescargasToml()));
    origen = t["origen"].value_or(std::string());
    if (!PaqTabla(t, todos)) throw std::runtime_error("paquete sin sus datos");
  } catch (const std::exception& ex) {
    REXLOG_WARN("dbz3 paquetes: descargas.toml no vale ({})", ex.what());
    return {};
  }
  while (!origen.empty() && (origen.back() == '/' || origen.back() == '\\')) origen.pop_back();
  if (origen.empty() || (origen.find("://") != std::string::npos && !VhdUrlValida(origen))) return {};   // http suelto, no
  return {origen, DescargasToml(), ElegirPaquetes(todos, ids)};
}

DescargaHistoria Descargas(const std::vector<std::string>& ids) {
  if (!kNovaDownloads || ids.empty()) return {};
  if (auto local = DescargasLocales(ids); !local.paquetes.empty()) return local;
  const std::string url = PaqUrlCatalogo();
  return {url.substr(0, url.rfind('/')), PaqToml(), ElegirPaquetes(PaquetesLista()->paquetes, ids)};
}
}  // namespace

void PaquetesLeerCatalogo(bool otra_vez) {
  if (!kNovaDownloads) { g_paq_estado = NovaState::kUnsupported; return; }
  if ((g_paq_leido && !otra_vez) || g_paq_busy || g_paq_leyendo.exchange(true)) return;
  g_paq_leido = true;
  std::thread([] {
    const auto acceso = PaqUrlCatalogo().starts_with("http://127.0.0.1:") ? NovaState::kReady : CatalogAccess();
    const auto estado = acceso != NovaState::kReady ? acceso : PaqLeer() ? NovaState::kReady : NovaState::kFailed;
    if (estado == NovaState::kFailed) REXLOG_WARN("dbz3 paquetes: no se pudo leer el catalogo");
    g_paq_estado = estado;
    ++g_paq_gen;
    g_paq_leyendo = false;
  }).detach();
}

std::shared_ptr<const PaquetesCatalogo> PaquetesLista() {
  std::lock_guard<std::mutex> lock(g_paq_mu);
  return g_paq_cat;
}

PaquetesEstado GetPaquetes() {
  std::lock_guard<std::mutex> lock(g_paq_mu);
  PaquetesEstado e = g_paq;
  e.leyendo = g_paq_leyendo;
  e.catalogo = e.leyendo ? NovaState::kLoading : g_paq_estado.load();
  e.trabajando = g_paq_busy;
  e.cancelando = g_paq_cancelar;
  e.generacion = g_paq_gen;
  return e;
}

// id -> huella del paquete instalado ("" = la carpeta esta, pero no la puso el launcher).
std::map<std::string, std::string> PaquetesInstalados() {
  std::map<std::string, std::string> r;
  std::ifstream in(ModsRoot() / "paquetes_instalados.json", std::ios::binary);
  const std::string s((std::istreambuf_iterator<char>(in)), {});
  std::error_code ec;
  for (const Paquete& p : PaquetesLista()->paquetes) {
    const bool ar = p.id == "another_road";
    if (ar ? !AnotherRoadInstalado() : p.id == "conversion" ? !fs::is_directory(ExeDir() / "res" / "conversion", ec)
           : !fs::is_directory(ModsRoot() / p.id, ec) && !fs::is_directory(ModsRoot() / (p.id + ".disabled"), ec)) continue;
    std::string& h = r[p.id];
    // el archivo lo escribe paquetes.py: "id": {"sha256": "<64>", ...}
    const size_t i = s.find("\"" + p.id + "\": {"), k = i == std::string::npos ? i : s.find("\"sha256\": \"", i);
    if (k != std::string::npos && k < s.find('}', i)) h = s.substr(k + 11, 64);
  }
  return r;
}

void PaquetesInstalar(const std::vector<std::string>& ids) {
  if (!kNovaDownloads || ids.empty()) return;
  PaqTrabajo(ids.size() == 1 && ids[0] == "another_road", [ids]() -> std::string {
    std::vector<Paquete> lista;
    for (const Paquete& p : PaquetesLista()->paquetes)
      if (std::find(ids.begin(), ids.end(), p.id) != ids.end()) lista.push_back(p);
    const std::string cat = PaqUrlCatalogo();
    return PaqInstalaLista(lista, cat.substr(0, cat.rfind('/')), PaqToml());
  }, ids.size() == 1 && ids[0] == "conversion");
}

std::vector<Paquete> DescargasHistoria(const std::vector<std::string>& ids) { return Descargas(ids).paquetes; }
void DescargasHistoriaInstalar(const std::vector<std::string>& ids) {
  if (auto descarga = Descargas(ids); !descarga.paquetes.empty())
    PaqTrabajo(false, [descarga = std::move(descarga)] {
      return PaqInstalaLista(descarga.paquetes, descarga.origen, descarga.catalogo);
    });
}

void PaquetesInstalarArchivo(const std::string& zip) {
  PaqTrabajo(false, [zip] { return PaqGuionCorre({"unico", "--archivo", zip}); });
}

void PaquetesQuitar(const std::vector<std::string>& ids) {
  if (ids.empty()) return;
  PaqTrabajo(ids.size() == 1 && ids[0] == "another_road", [ids] {
    std::vector<std::string> a{"quitar"};
    for (const std::string& i : ids) a.insert(a.end(), {"--id", i});
    return PaqGuionCorre(a);
  }, ids.size() == 1 && ids[0] == "conversion");
}

void PaquetesCancelar() { g_paq_cancelar = true; }

void CompactarRoster() {
#ifdef _WIN32
  std::thread([] { EjecutarGuion(PaqGuion(), {"compactar", "--juego", rex::path_to_utf8(ExeDir())}, nullptr, nullptr); }).detach();
#endif
}

bool AnotherRoadInstalado() {
  std::error_code ec;
  return fs::is_regular_file(ExeDir() / "res" / "another_road" / "campana.toml", ec);
}

// Tambien vale puesta a mano (copia propia, carpeta de desarrollo): basta con que este el conversor principal.
bool ConversionInstalada() {
  std::error_code ec;
  return fs::is_regular_file(ExeDir() / "awo_tools" / "b1port.py", ec);
}

void SetAbrirLauncher(std::function<void()> abrir) { g_abrir_launcher = std::move(abrir); }

bool PedirAnotherRoad() {
  if (AnotherRoadInstalado()) return false;
  REXLOG_INFO("dbz3 paquetes: Another Road sin descargar; se ofrece en el launcher");
  g_ar_pedido = true;
  DeferUi([] { if (g_abrir_launcher) g_abrir_launcher(); });
  return true;
}
bool TomarPedidoAnotherRoad() { return g_ar_pedido.exchange(false); }

}  // namespace dbz3::launcher
