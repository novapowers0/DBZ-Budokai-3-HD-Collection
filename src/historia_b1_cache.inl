// TRG1-ABRIR12: rehace en el equipo del jugador la cache de una escena B1 (src/escena_b1_1910.inl) desde SU ISO PAL.
// No se reparte nada del juego: `mod center hd/historia_b1/escena_NNNN.toml` es la linea de tiempo (metadatos) y
// `escena_NNNN.receta` dice de donde sale cada fichero binario en DATA_EN.AFS (tools/historia_b1_receta.py):
// `nombre entrada hijo bytes fnv1a64`, hijo -1 = la entrada entera, si no el hijo del #AMB (HijoAmb). Se comprueba
// tamano + huella de cada pieza: una ISO distinta no deja cache a medias. Incluido dentro de namespace dbz3::pasarela.
inline uint64_t Fnv1a64B1(const std::vector<uint8_t>& b) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint8_t x : b) h = (h ^ x) * 0x100000001b3ull;
  return h;
}

inline bool GenerarCacheB1(const std::filesystem::path& iso, const std::filesystem::path& recetas, int spx,
                           const std::filesystem::path& destino, std::string& error) {
  namespace fs = std::filesystem;
  const std::string base = "escena_" + std::to_string(spx);
  std::ifstream r(recetas / (base + ".receta"));
  std::error_code ec;
  if (!r || !fs::is_regular_file(recetas / (base + ".toml"), ec)) return error = "sin receta " + base, false;
  AfsPs2 afs;
  if (!afs.Abrir(iso, "DATA_EN.AFS")) return error = "la ISO no trae DATA_EN.AFS", false;
  const auto ticks = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  const fs::path tmp = destino.parent_path() / (destino.filename().string() + ".tmp" + ticks);
  fs::create_directories(tmp, ec);
  if (ec) return error = "no se pudo crear " + tmp.string(), false;
  std::map<long, std::vector<uint8_t>> entradas;
  std::string linea;
  int piezas = 0;
  while (std::getline(r, linea)) {
    if (linea.empty() || linea[0] == '#') continue;
    std::istringstream s(linea);
    std::string nombre, huella;
    long entrada = -1, hijo = -2;
    size_t tam = 0;
    if (!(s >> nombre >> entrada >> hijo >> tam >> huella) || nombre.find_first_of("/\\:") != std::string::npos ||
        nombre.find("..") != std::string::npos || entrada < 0 || hijo < -1 || huella.size() != 16)
      return error = "receta ilegible: " + linea, false;
    auto it = entradas.find(entrada);
    if (it == entradas.end()) it = entradas.emplace(entrada, afs.Entrada(size_t(entrada))).first;
    const std::vector<uint8_t> b = hijo < 0 ? it->second : HijoAmb(it->second, uint32_t(hijo));
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(Fnv1a64B1(b)));
    if (b.size() != tam || huella != hex) return error = "tu ISO no coincide (" + nombre + ")", false;
    std::ofstream o(tmp / nombre, std::ios::binary | std::ios::trunc);
    o.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    if (!o) return error = "no se pudo escribir " + nombre, false;
    ++piezas;
  }
  fs::copy_file(recetas / (base + ".toml"), tmp / (base + ".toml"), fs::copy_options::overwrite_existing, ec);
  if (ec || !piezas) return error = "receta vacia o toml no copiado", false;
  if (fs::exists(destino, ec)) fs::rename(destino, destino.parent_path() / (destino.filename().string() + ".viejo" + ticks), ec);
  fs::rename(tmp, destino, ec);
  if (ec) return error = "no se pudo colocar la cache: " + ec.message(), false;
  return true;
}
