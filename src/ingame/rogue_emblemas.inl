// SPDX-License-Identifier: MIT
// Se incluye en native_ui.cpp, donde viven el lector AFS y el decodificador DDS.
namespace emblemas_rogue {

struct Caja {
  int x0, y0, x1, y1;
};

enum Pieza { Atlas, Tienda, Evento, OrbeKi, OrbeCuerpo, OrbeInstinto,
             OrbeEvolucion, OrbeTienda, OrbeEvento, OrbeDescanso, Total };

struct Fuente {
  int entrada;
  uint64_t hash;
  int ancho, alto;
};

// XXH3 del nivel base. Ambas regiones tienen estas mismas diez piezas.
constexpr std::array<Fuente, Total> kFuentes{{
    {0,    0x82b3f794319f2840ull, 256, 256},
    {1878, 0x7c82552eff748a7full, 256, 256},
    {1878, 0x0c0e1eabb251505eull, 128, 256},
    {2043, 0x1a7a14a5a6d29125ull, 256, 256},
    {2043, 0x1566196f71550457ull, 256, 256},
    {2043, 0xd8a6162cd07a79fdull, 256, 256},
    {2043, 0x2502d2e0280c90ecull, 256, 256},
    {2043, 0x1f6af7c21000ba25ull, 256, 256},
    {2043, 0x19ab14e894d15705ull, 256, 256},
    {2043, 0xa98c794a416a1441ull, 256, 256},
}};

struct Receta {
  const char* nombre;
  Pieza orbe, icono;
  Caja caja;          // Exclusiva a la derecha y abajo. Vacía: usar la textura entera.
  int ancho, alto;    // Atlas: el ancho se calcula conservando la proporción.
  int dy;
};

constexpr Receta kRecetas[] = {
    {"retos/rogue_ki",        OrbeKi,        Atlas,  {0, 50, 48, 95},     0, 150,  0},
    {"retos/rogue_cuerpo",    OrbeCuerpo,    Atlas,  {51, 0, 96, 45},     0, 150,  0},
    {"retos/rogue_instinto",  OrbeInstinto,  Atlas,  {191, 96, 231, 136}, 0, 150,  0},
    {"retos/rogue_evolucion", OrbeEvolucion, Atlas,  {4, 98, 34, 142},    0, 160,  0},
    {"retos/rogue_tienda",    OrbeTienda,    Tienda, {},                178, 118,  0},
    {"retos/rogue_evento",    OrbeEvento,    Evento, {},                116, 160, -4},
    {"retos/rogue_descanso",  OrbeDescanso,  Atlas,  {191, 0, 243, 47},   0, 150,  0},
};

constexpr std::array kEntradas{0, 1878, 2043};
constexpr int kLienzo = 256;
using Piezas = std::array<Image, Total>;

Image Vacia(int w, int h) { return {w, h, std::vector<uint8_t>(size_t(w) * h * 4)}; }

template <class Imagen>
auto Pixel(Imagen& im, int x, int y) {
  return im.rgba.data() + (size_t(y) * im.w + x) * 4;
}

Image Recortar(const Image& im, Caja caja, int margen = 0) {
  if (im.rgba.empty()) return {};
  if (caja.x1 == 0) caja = {0, 0, im.w, im.h};

  Caja visible{caja.x1, caja.y1, caja.x0, caja.y0};
  for (int y = caja.y0; y < caja.y1; ++y) {
    for (int x = caja.x0; x < caja.x1; ++x) {
      if (Pixel(im, x, y)[3] <= 24) continue;
      visible.x0 = std::min(visible.x0, x);
      visible.y0 = std::min(visible.y0, y);
      visible.x1 = std::max(visible.x1, x + 1);
      visible.y1 = std::max(visible.y1, y + 1);
    }
  }
  if (visible.x0 >= visible.x1 || visible.y0 >= visible.y1) return {};
  const int w = visible.x1 - visible.x0, h = visible.y1 - visible.y0;
  auto recorte = Vacia(w + 2 * margen, h + 2 * margen);
  for (int y = 0; y < h; ++y)
    std::memcpy(Pixel(recorte, margen, margen + y), Pixel(im, visible.x0, visible.y0 + y), size_t(w) * 4);
  return recorte;
}

bool ColorCercano(const uint8_t* a, const uint8_t* b) {
  int distancia = 0;
  for (int c = 0; c < 4; ++c) distancia += std::abs(int(a[c]) - int(b[c]));
  return distancia < 60;
}

Image AmpliarEPX(const Image& im) {
  auto doble = Vacia(im.w * 2, im.h * 2);
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      const auto* centro = Pixel(im, x, y);
      const uint8_t* vertical[] = {Pixel(im, x, std::max(0, y - 1)), Pixel(im, x, std::min(im.h - 1, y + 1))};
      const uint8_t* horizontal[] = {Pixel(im, std::max(0, x - 1), y), Pixel(im, std::min(im.w - 1, x + 1), y)};
      for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
          const auto* v = vertical[dy];
          const auto* h = horizontal[dx];
          const bool esquina = ColorCercano(v, h) && !ColorCercano(v, horizontal[1 - dx]) &&
                               !ColorCercano(h, vertical[1 - dy]);
          std::memcpy(Pixel(doble, 2 * x + dx, 2 * y + dy), esquina ? v : centro, 4);
        }
      }
    }
  }
  return doble;
}

// Filtros separables: una pasada por eje y redondeo a 8 bits entre pasadas.
struct Filtro {
  int inicio;
  std::vector<float> pesos;
};

template <class Nucleo>
Image FiltrarEje(const Image& im, int destino, bool horizontal, double radio, bool extender, Nucleo nucleo) {
  const int origen = horizontal ? im.w : im.h;
  const int lineas = horizontal ? im.h : im.w;
  const double paso = double(origen) / destino;
  const double escala = std::max(1.0, paso);
  const double alcance = escala * radio;
  auto out = Vacia(horizontal ? destino : lineas, horizontal ? lineas : destino);
  std::vector<Filtro> filtros;
  filtros.reserve(destino);
  for (int p = 0; p < destino; ++p) {
    const double centro = (p + 0.5) * paso - 0.5;
    int a = int(std::ceil(centro - alcance)), b = int(std::floor(centro + alcance));
    if (!extender) {
      a = std::max(a, 0);
      b = std::min(b, origen - 1);
    }
    Filtro filtro{a, {}};
    double suma = 0;
    for (int i = a; i <= b; ++i) {
      const double peso = nucleo((i - centro) / escala);
      filtro.pesos.push_back(float(peso));
      suma += peso;
    }
    for (float& peso : filtro.pesos) peso = float(peso / suma);
    filtros.push_back(std::move(filtro));
  }
  for (int linea = 0; linea < lineas; ++linea) {
    for (int p = 0; p < destino; ++p) {
      const auto& f = filtros[p];
      float suma[4]{};
      for (int k = 0; const float peso : f.pesos) {
        const int i = std::clamp(f.inicio + k++, 0, origen - 1);
        const auto* pixel = horizontal ? Pixel(im, i, linea) : Pixel(im, linea, i);
        for (int c = 0; c < 4; ++c) suma[c] += pixel[c] * peso;
      }
      auto* pixel = horizontal ? Pixel(out, p, linea) : Pixel(out, linea, p);
      for (int c = 0; c < 4; ++c) pixel[c] = uint8_t(std::clamp(int(suma[c] + 0.5f), 0, 255));
    }
  }
  return out;
}

Image Gauss(const Image& im, double sigma) {
  const auto peso = [=](double x) { return std::exp(-0.5 * (x / sigma) * (x / sigma)); };
  return FiltrarEje(FiltrarEje(im, im.w, true, 3 * sigma, true, peso), im.h, false, 3 * sigma, true, peso);
}

Image Lanczos(Image im, int w, int h) {
  if (im.w == w && im.h == h) return im;
  const auto sinc = [](double x) {
    x *= std::numbers::pi;
    return x == 0 ? 1.0 : std::sin(x) / x;
  };
  const auto peso = [&](double x) { return std::abs(x) < 3 ? sinc(x) * sinc(x / 3) : 0.0; };
  for (size_t i = 0; i < im.rgba.size(); i += 4) {
    const int a = im.rgba[i + 3];
    for (int c = 0; c < 3; ++c) im.rgba[i + c] = uint8_t((int(im.rgba[i + c]) * a + 127) / 255);
  }
  if (im.w != w) im = FiltrarEje(im, w, true, 3, false, peso);
  if (im.h != h) im = FiltrarEje(im, h, false, 3, false, peso);
  for (size_t i = 0; i < im.rgba.size(); i += 4) {
    const int a = im.rgba[i + 3];
    if (a == 0) continue;
    for (int c = 0; c < 3; ++c) im.rgba[i + c] = uint8_t(std::min(255, int(im.rgba[i + c]) * 255 / a));
  }
  return im;
}

Image IconoGrande(Image im, int alto) {
  const int ancho = int(std::nearbyint(double(im.w) * alto / im.h));
  for (size_t i = 0; i < im.rgba.size(); i += 4) {
    const int a = im.rgba[i + 3] < 8 ? 0 : im.rgba[i + 3];
    im.rgba[i + 3] = uint8_t(a);
    for (int c = 0; c < 3; ++c) im.rgba[i + c] = uint8_t(int(im.rgba[i + c]) * a / 255);
  }
  for (int paso = 0; paso < 3; ++paso) im = AmpliarEPX(im);
  im = Lanczos(Gauss(im, 3), ancho, alto);
  for (size_t i = 0; i < im.rgba.size(); i += 4) {
    const int a = im.rgba[i + 3];
    for (int c = 0; c < 3; ++c) {
      const double color = a == 0 ? 0 : int(im.rgba[i + c]) / std::max(a / 255.0, 0.01);
      im.rgba[i + c] = uint8_t(std::min(255.0, color));
    }
    im.rgba[i + 3] = uint8_t(std::clamp((a / 255.0 - 0.3) / 0.4, 0.0, 1.0) * 255);
  }
  const auto suave = Gauss(im, 1.2);
  for (size_t i = 0; i < im.rgba.size(); ++i) {
    const int p = im.rgba[i];
    im.rgba[i] = uint8_t(std::clamp(p + (p - suave.rgba[i]) * 90 / 100, 0, 255));
  }
  return im;
}

void Superponer(Image& base, const Image& capa, int x0, int y0) {
  for (int y = std::max(0, -y0); y < std::min(capa.h, base.h - y0); ++y) {
    for (int x = std::max(0, -x0); x < std::min(capa.w, base.w - x0); ++x) {
      const auto* src = Pixel(capa, x, y);
      if (!src[3]) continue;
      auto* dst = Pixel(base, x0 + x, y0 + y);
      const int nuevo = src[3] * 255, anterior = dst[3] * (255 - src[3]);
      const int suma = nuevo + anterior;
      for (int c = 0; c < 3; ++c) dst[c] = uint8_t((src[c] * nuevo + dst[c] * anterior + suma / 2) / suma);
      dst[3] = uint8_t((suma + 127) / 255);
    }
  }
}

Image Componer(const Receta& receta, const Piezas& piezas) {
  auto orbe = Recortar(piezas[receta.orbe], {});
  auto icono = Recortar(piezas[receta.icono], receta.caja, receta.icono == Atlas ? 2 : 0);
  if (orbe.rgba.empty() || icono.rgba.empty()) return {};
  icono = receta.icono == Atlas ? IconoGrande(std::move(icono), receta.alto)
                                : Lanczos(std::move(icono), receta.ancho, receta.alto);

  auto emblema = Vacia(kLienzo, kLienzo);
  Superponer(emblema, Lanczos(std::move(orbe), 236, 236), 10, 10);
  const int x = (kLienzo - icono.w) / 2, y = (kLienzo - icono.h) / 2 + receta.dy;
  auto sombra = Vacia(kLienzo, kLienzo);
  for (int j = 0; j < icono.h; ++j) {
    for (int i = 0; i < icono.w; ++i) {
      const int sx = x + 4 + i, sy = y + 6 + j;
      if (sx < 0 || sx >= kLienzo || sy < 0 || sy >= kLienzo) continue;
      auto* p = Pixel(sombra, sx, sy);
      const int a = Pixel(icono, i, j)[3];
      p[2] = uint8_t((20 * a + 127) / 255);
      p[3] = uint8_t((150 * a + 127) / 255);
    }
  }
  Superponer(emblema, Gauss(sombra, 4), 0, 0);
  Superponer(emblema, icono, x, y);
  return emblema;
}

std::filesystem::path Archivo(const std::filesystem::path& dir, bool eu) {
  std::error_code ec;
  const auto usi = dir / "data_usi.afs";
  if (!eu && std::filesystem::is_regular_file(usi, ec)) return usi;
  return dir / "data_eng.afs";
}

void Recoger(Piezas& piezas, int entrada, uint64_t hash, std::span<const uint8_t> dds) {
  for (size_t i = 0; i < kFuentes.size(); ++i) {
    const Fuente& f = kFuentes[i];
    if (entrada != f.entrada || hash != f.hash || !piezas[i].rgba.empty()) continue;
    if (Le32(dds.data() + 16) == unsigned(f.ancho) && Le32(dds.data() + 12) == unsigned(f.alto))
      DecodeDds(dds.data(), dds.size(), piezas[i]);
    return;
  }
}

}  // namespace emblemas_rogue
