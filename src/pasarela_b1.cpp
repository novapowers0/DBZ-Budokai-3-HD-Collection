// dbz3 - Pasarela de modos: lectura de la ISO de Budokai 1 (PS2) del jugador, en tiempo de ejecucion y sin extraerla.
// Misma logica que "mod center hd/pasarela/pasarela.py" (referencia reproducible; docs/16_pasarela_modos/):
//   - ISO 9660: SYSTEM.CNF (BOOT2) -> ELF de arranque; /USR/DATA_<idioma>.AFS.
//   - ELF: 11 registros de 128 B del modo de Mr. Satan (firma: personaje 21 en +0x20, modo 3 en +0x70, float 1.0
//     en +0x0C de los 11); nombres de escenario (registros de 0x98 B, "CELL RING").
//   - Historia: los registros de 128 B de antes de esa tabla (misma estructura, modo 0/6/7, +0x28 capitulo; europea:
//     43 desde 0x35CA40), hacia atras mientras sean validos.
//   - AFS: banco de charlas = #AMT de 22 imagenes tras #AMA, #AMT(10), #AMA, #AMT(26) (europea: 665-669); el #AMT(26)
//     es el resultado (tablon, "Challenger Nth", puntos, cifras, caras) y el #AMT(10) el titulo (dificultades).
//   - #AMT PS2: entradas de 0x30 (+0x08 PSM 0x14/0x13, +0x10 ancho/alto u16, +0x14 datos, +0x18 tamano, +0x24 CLUT,
//     +0x28 tamano); cabecera GIF de 32 B delante de datos y CLUT; 4 bpp lineal (nibble bajo = pixel par); CLUT RGBA
//     con alfa 0..0x80; la de 256 en orden CSM1.
// Nada de esto se guarda en disco ni va en la version publicada.
#include "pasarela.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <tuple>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>

#include "launcher/settings.h"
#include "launcher/i18n.h"
#include "launcher/launcher_state.h"

#if REX_PLATFORM_WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

#include "iw_iop.h"

namespace dbz3::pasarela {
namespace {

constexpr uint32_t kSector = 2048;
constexpr int kSatan = 21, kModoSatan = 3, kRec = 128, kCombates = 11;
// B1 -> B3 (importar.B1_DONOR)
constexpr int kB1aB3[] = {0, 2, 3, 7, 10, 8, 11, 12, 13, 18, 19, 20, 21, 38, 19, 27, 28, 29, 30, 32, 33, 14, 42, 43, 5};

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}
uint32_t U32(const std::vector<uint8_t>& b, size_t o) {
  return o + 4 <= b.size() ? uint32_t(b[o]) | uint32_t(b[o + 1]) << 8 | uint32_t(b[o + 2]) << 16 | uint32_t(b[o + 3]) << 24
                           : 0;
}
uint16_t U16(const std::vector<uint8_t>& b, size_t o) {
  return o + 2 <= b.size() ? uint16_t(b[o] | b[o + 1] << 8) : 0;
}

// ISO 9660 de solo lectura (rutas en minusculas, sin ";1").
class Iso {
 public:
  bool Open(const std::filesystem::path& p) {
    f_.open(p, std::ios::binary);
    if (!f_) return false;
    std::vector<uint8_t> pvd = Read(uint64_t(16) * kSector, kSector);
    if (pvd.size() < 190 || std::memcmp(&pvd[1], "CD001", 5) != 0) return false;
    Walk(U32(pvd, 156 + 2), U32(pvd, 156 + 10), "", 0);
    return !files_.empty();
  }
  // ruta sin distinguir mayusculas; `name` puede ser solo el nombre del fichero
  std::string Find(const std::string& name) const {
    const std::string n = Lower(name[0] == '/' ? name : "/" + name);
    if (files_.count(n)) return n;
    for (const auto& [p, v] : files_) {
      if (p.size() >= n.size() && p.compare(p.size() - n.size(), n.size(), n) == 0) return p;
    }
    return {};
  }
  std::pair<uint32_t, uint32_t> Info(const std::string& p) const {
    auto it = files_.find(p);
    return it == files_.end() ? std::pair<uint32_t, uint32_t>{0, 0} : it->second;
  }
  std::vector<uint8_t> ReadFile(const std::string& p, uint64_t off, uint32_t n) {
    const auto [lba, size] = Info(p);
    if (!lba || off >= size) return {};
    return Read(uint64_t(lba) * kSector + off, uint32_t(std::min<uint64_t>(n, size - off)));
  }
  std::vector<uint8_t> Read(uint64_t off, uint32_t n) {
    std::vector<uint8_t> b(n);
    f_.clear();
    f_.seekg(std::streamoff(off));
    f_.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
    b.resize(size_t(std::max<std::streamsize>(0, f_.gcount())));
    return b;
  }

 private:
  void Walk(uint32_t lba, uint32_t size, const std::string& prefix, int depth) {
    if (depth > 8 || size > (16u << 20)) return;
    const std::vector<uint8_t> d = Read(uint64_t(lba) * kSector, (size + kSector - 1) / kSector * kSector);
    for (size_t o = 0; o < d.size();) {
      const uint8_t len = d[o];
      if (len == 0) {
        o = (o / kSector + 1) * kSector;
        continue;
      }
      if (o + 33 > d.size()) break;
      const uint32_t elba = U32(d, o + 2), esize = U32(d, o + 10);
      const uint8_t flags = d[o + 25], nlen = d[o + 32];
      std::string name(reinterpret_cast<const char*>(&d[o + 33]), std::min<size_t>(nlen, d.size() - o - 33));
      o += len;
      if (name.empty() || name[0] == '\0' || name[0] == '\1') continue;
      if (const size_t semi = name.find(';'); semi != std::string::npos) name.resize(semi);
      const std::string full = prefix + "/" + Lower(name);
      if (flags & 2) Walk(elba, esize, full, depth + 1);
      else files_[full] = {elba, esize};
    }
  }
  std::ifstream f_;
  std::map<std::string, std::pair<uint32_t, uint32_t>> files_;
};

std::string BootElf(Iso& iso) {
  const std::string cnf_path = iso.Find("system.cnf");
  const std::vector<uint8_t> cnf = iso.ReadFile(cnf_path, 0, 512);
  const std::string text(cnf.begin(), cnf.end());
  for (size_t p = 0; (p = Lower(text).find("boot2", p)) != std::string::npos; ++p) {
    size_t e = text.find('=', p);
    if (e == std::string::npos) break;
    std::string name = text.substr(e + 1, text.find_first_of("\r\n", e) - e - 1);
    if (const size_t c = Lower(name).find("cdrom0:"); c != std::string::npos) name = name.substr(c + 7);
    name.erase(0, name.find_first_not_of(" \\/"));
    if (const size_t semi = name.find(';'); semi != std::string::npos) name.resize(semi);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return iso.Find(name);
  }
  return {};
}

CombateB1 Registro(const std::vector<uint8_t>& elf, size_t o, const std::vector<std::string>& esc) {
  CombateB1 c;
  c.jugador_b1 = elf[o + 0x20];
  c.forma_jugador = elf[o + 0x22];
  c.vida_jugador = U16(elf, o + 0x2A);
  c.ki_jugador = U16(elf, o + 0x2C);
  c.capitulo = int16_t(U16(elf, o + 0x28));
  c.modo = elf[o + 0x70];
  c.rival_b1 = elf[o + 0x50];
  c.rival = B1aB3(c.rival_b1);
  c.variante = elf[o + 0x51];
  c.forma = elf[o + 0x52];
  c.cantidad = std::max(1, int(U16(elf, o + 0x56)));
  c.arrastra_vida = c.vida_jugador == 0xFFFF;
  c.vida_rival = U16(elf, o + 0x5A);
  c.ki_rival = U16(elf, o + 0x5C);
  c.escenario_b1 = elf[o + 0x71];
  if (c.escenario_b1 < int(esc.size())) c.escenario_nombre = esc[size_t(c.escenario_b1)];
  c.musica = elf[o + 0x72];
  c.tiempo = int32_t(U32(elf, o + 0x74));
  return c;
}

int TablaSatan(const std::vector<uint8_t>& elf) {
  for (size_t p = 0; p + size_t(kRec) * kCombates <= elf.size(); p += 16) {
    bool ok = true;
    for (int k = 0; k < kCombates && ok; ++k) {
      const size_t o = p + size_t(kRec) * k;
      ok = elf[o + 0x20] == kSatan && elf[o + 0x70] == kModoSatan && elf[o + 0x0F] == 0x3F;
    }
    if (ok) return int(p);
  }
  return -1;
}

std::vector<std::string> Escenarios(const std::vector<uint8_t>& elf) {
  auto nombre = [&](size_t i) {
    std::string n;
    for (size_t k = i; k < i + 16 && k < elf.size() && elf[k]; ++k) {
      if (elf[k] < 32 || elf[k] >= 127) return std::string();
      n += char(elf[k]);
    }
    return n;
  };
  static const char kCell[] = "CELL RING";
  auto it = std::search(elf.begin(), elf.end(), kCell, kCell + sizeof(kCell));   // con el 0 final
  if (it == elf.end()) return {};
  size_t i = size_t(it - elf.begin());
  while (i >= 0x98 && nombre(i - 0x98).size() >= 3) i -= 0x98;
  std::vector<std::string> out;
  for (std::string n; (n = nombre(i)).size() >= 2; i += 0x98) out.push_back(n);
  return out;
}

struct Afs {
  Iso* iso = nullptr;
  std::string path;
  std::vector<std::pair<uint32_t, uint32_t>> tab;
  bool Open(Iso& i, const std::string& p) {
    iso = &i;
    path = p;
    const std::vector<uint8_t> h = i.ReadFile(p, 0, 8);
    if (h.size() < 8 || std::memcmp(h.data(), "AFS", 3) != 0) return false;
    const uint32_t n = std::min<uint32_t>(U32(h, 4), 65536);
    const std::vector<uint8_t> t = i.ReadFile(p, 8, 8 * n);
    for (uint32_t k = 0; k + 1 <= n && 8 * k + 8 <= t.size(); ++k) tab.push_back({U32(t, 8 * k), U32(t, 8 * k + 4)});
    return !tab.empty();
  }
  std::vector<uint8_t> Entry(size_t k, uint32_t n = 0xFFFFFFFF) {
    if (k >= tab.size() || !tab[k].second) return {};
    return iso->ReadFile(path, tab[k].first, std::min(n, tab[k].second));
  }
};

int AmtN(const std::vector<uint8_t>& h) {
  return h.size() >= 0x14 && std::memcmp(h.data(), "#AMT", 4) == 0 ? int(U32(h, 0x10)) : -1;
}
bool EsAma(const std::vector<uint8_t>& h) { return h.size() >= 4 && std::memcmp(h.data(), "#AMA", 4) == 0; }

int BancoCharlas(Afs& afs) {
  auto ok = [&](size_t k) {
    if (k < 4 || k >= afs.tab.size()) return false;
    return EsAma(afs.Entry(k - 4, 0x20)) && AmtN(afs.Entry(k - 3, 0x20)) == 10 && EsAma(afs.Entry(k - 2, 0x20)) &&
           AmtN(afs.Entry(k - 1, 0x20)) == 26 && AmtN(afs.Entry(k, 0x20)) == 22;
  };
  if (ok(669)) return 669;
  for (size_t k = 4; k < afs.tab.size(); ++k) {
    if (AmtN(afs.Entry(k, 0x20)) == 22 && ok(k)) return int(k);
  }
  return -1;
}

Imagen Textura(const std::vector<uint8_t>& amt, int j) {
  Imagen img;
  const uint32_t n = U32(amt, 0x10), idx = U32(amt, 0x14);
  if (j < 0 || uint32_t(j) >= n) return img;
  const uint32_t e = U32(amt, idx + 4 * uint32_t(j));
  if (!e || e + 0x30 > amt.size()) return img;
  const uint32_t psm = U32(amt, e + 0x08), w = U16(amt, e + 0x10), h = U16(amt, e + 0x12);
  const uint32_t data = U32(amt, e + 0x14) + 0x20, dsize = U32(amt, e + 0x18);
  const uint32_t clut = U32(amt, e + 0x24) + 0x20, csize = U32(amt, e + 0x28);
  const uint32_t nc = std::min<uint32_t>(csize / 4, 256);
  if (!w || !h || w > 2048 || h > 2048 || (psm != 0x14 && psm != 0x13) || clut + 4 * nc > amt.size()) return img;
  uint8_t pal[256][4] = {};
  for (uint32_t i = 0; i < nc; ++i) {
    uint32_t s = i;
    if (nc == 256) s = (i & ~0x18u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);   // CSM1
    const uint8_t* c = &amt[clut + 4 * s];
    pal[i][0] = c[0];
    pal[i][1] = c[1];
    pal[i][2] = c[2];
    pal[i][3] = uint8_t(std::min(255, c[3] * 2));
  }
  img.w = int(w);
  img.h = int(h);
  img.rgba.assign(size_t(w) * h * 4, 0);
  for (uint32_t i = 0; i < w * h; ++i) {
    uint32_t v = 0;
    if (psm == 0x14) {
      const uint32_t o = data + (i >> 1);
      if ((i >> 1) < dsize && o < amt.size()) v = (i & 1) ? amt[o] >> 4 : amt[o] & 0xF;
    } else if (i < dsize && data + i < amt.size()) {
      v = amt[data + i];
    }
    std::memcpy(&img.rgba[size_t(i) * 4], pal[v & 0xFF], 4);
  }
  return img;
}

const char* SufijoAfs(const std::string& lang) {
  if (lang == "es") return "data_sp.afs";
  if (lang == "fr") return "data_fr.afs";
  if (lang == "de") return "data_ge.afs";
  if (lang == "it") return "data_it.afs";
  return "data_en.afs";
}

// G01-iw-iso B-06 (studies 2): el IW europeo trae DATA_ENG/FRA/GER/ITA/SPN (1532 entradas cada uno); antes se pedia
// siempre DATA_ENG aunque el juego estuviera en espanol, frances, aleman o italiano. Orden: idioma del jugador
// (dbz3_language) -> DATA_ENG -> DATA_USA (copia USA). Solo se aplica a la familia DATA_USA/DATA_ENG de IW.
std::vector<std::string> AfsIwPreferidos(const std::string& pedido) {
  const std::string n = Lower(pedido);
  if (n != "data_usa.afs" && n != "data_eng.afs") return {pedido};
  std::vector<std::string> out;
  auto anadir = [&out](const std::string& s) {
    const std::string l = Lower(s);
    if (std::none_of(out.begin(), out.end(), [&l](const std::string& x) { return Lower(x) == l; })) out.push_back(s);
  };
  switch (dbz3::settings::Language()) {
    case 3: anadir("data_ger.afs"); break;
    case 4: anadir("data_fra.afs"); break;
    case 5: anadir("data_spn.afs"); break;
    case 6: anadir("data_ita.afs"); break;
    default: anadir("data_eng.afs"); break;   // 1 EN, 2 JP (IW no trae japones) y fuera de rango
  }
  anadir("data_eng.afs");
  anadir("data_usa.afs");
  anadir(pedido);
  return out;
}

}  // namespace

int B1aB3(int id_b1) { return id_b1 >= 0 && id_b1 < int(std::size(kB1aB3)) ? kB1aB3[id_b1] : 0; }

namespace T = dbz3::i18n;

namespace {
// ps2_games/<nombre>.ruta -> su ISO (o carpeta); vacia si ya no existe. Otro archivo: el mismo.
std::filesystem::path Destino(const std::filesystem::path& e) {
  std::string n = Lower(e.filename().string());
  if (n.size() < 5 || n.compare(n.size() - 5, 5, ".ruta") != 0) return e;
  std::ifstream f(e, std::ios::binary);
  std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  std::error_code ec;
  const std::filesystem::path p = std::filesystem::u8path(s);
  return !s.empty() && std::filesystem::exists(p, ec) ? p : std::filesystem::path();
}
bool EsRuta(const std::string& n) { return n.size() > 5 && n.compare(n.size() - 5, 5, ".ruta") == 0; }
}  // namespace

// HUECOS (11/11, feedback 1.4.6 punto 5): carpeta de los juegos de PS2/PSP. Vacio (de serie) = ps2_games junto a los
// ajustes, como siempre; el launcher (Juego > Contenido de tus juegos de PS2) deja elegir otra. DBZ3_PS2_GAMES (pruebas) manda.
REXCVAR_DEFINE_STRING(dbz3_ps2_games_dir, "", "DBZ3/Pasarela",
                      "Folder with your PS2/PSP games (empty: ps2_games next to the game)");
std::filesystem::path CarpetaPs2() {
  if (const char* e = std::getenv("DBZ3_PS2_GAMES")) return e;
  const std::filesystem::path p = std::filesystem::u8path(REXCVAR_GET(dbz3_ps2_games_dir));
  std::error_code ec;
  if (!p.empty() && std::filesystem::is_directory(p, ec)) return p;   // una carpeta que ya no existe no cuenta
  return dbz3::settings::UserSettingsPath().parent_path() / "ps2_games";
}

std::filesystem::path BuscarIsoB1() {
  std::vector<std::filesystem::path> dirs;   // DBZ3_PS2_GAMES (pruebas) sustituye a la carpeta junto al juego
  dirs.push_back(CarpetaPs2());
  std::error_code ec;
  for (const auto& d : dirs) {
    std::vector<std::filesystem::path> isos;
    for (const auto& e : std::filesystem::directory_iterator(d, ec)) {
      const std::string n = Lower(e.path().filename().string());
      // como iso.find_game("b1"): "... Budokai (Europe) ...", "(USA)"...; ni Shin Budokai ni Budokai 2/3
      if (e.is_regular_file(ec) && ((n.size() > 4 && n.compare(n.size() - 4, 4, ".iso") == 0) || EsRuta(n)) &&
          (n.find("budokai (") != std::string::npos || n.find("budokai 1") != std::string::npos) &&
          n.find("shin") == std::string::npos) {
        if (const auto p = Destino(e.path()); !p.empty()) isos.push_back(p);
      }
    }
    std::sort(isos.begin(), isos.end());
    if (!isos.empty()) return isos.front();
  }
  return {};
}

bool LeerLeyendaSatan(const std::filesystem::path& path, const std::string& lang, DatosB1& out, std::string& error) {
  Iso iso;
  if (!iso.Open(path)) {
    error = "no es una ISO legible: " + path.string();
    return false;
  }
  out = DatosB1{};
  out.iso = path.filename().string();
  out.ruta = path;
  out.elf = BootElf(iso);
  const std::vector<uint8_t> elf = iso.ReadFile(out.elf, 0, iso.Info(out.elf).second);
  const int tabla = TablaSatan(elf);
  if (out.elf.empty() || tabla < 0) {
    error = "sin la tabla de la leyenda de Mr. Satan en " + (out.elf.empty() ? std::string("(sin ELF)") : out.elf);
    return false;
  }
  out.tabla = uint32_t(tabla);
  const std::vector<std::string> esc = Escenarios(elf);
  for (int k = 0; k < kCombates; ++k) out.combates.push_back(Registro(elf, size_t(tabla) + size_t(kRec) * k, esc));
  // historia: hacia atras desde la tabla del modo mientras el registro sea valido (1.0 en +0x0C, personajes de B1,
  // modo de historia)
  for (size_t o = size_t(tabla); o >= size_t(kRec);) {
    o -= size_t(kRec);
    const bool ok = elf[o + 0x0F] == 0x3F && elf[o + 0x20] < std::size(kB1aB3) && elf[o + 0x50] < std::size(kB1aB3) &&
                    (elf[o + 0x70] == 0 || elf[o + 0x70] == 6 || elf[o + 0x70] == 7);
    if (!ok) break;
    out.historia.insert(out.historia.begin(), Registro(elf, o, esc));
  }
  // imagenes en el idioma del juego (o el ingles, o el primer DATA_*.AFS)
  std::string afs_path = iso.Find(SufijoAfs(lang));
  if (afs_path.empty()) afs_path = iso.Find("data_en.afs");
  Afs afs;
  if (afs_path.empty() || !afs.Open(iso, afs_path)) return true;   // combates sin imagenes: el modo usa textos propios
  const int banco = BancoCharlas(afs);
  if (banco < 0) return true;
  out.afs = afs_path + " #" + std::to_string(banco);
  out.idioma = lang;
  const std::vector<uint8_t> charlas = afs.Entry(size_t(banco));
  for (int j = 0; j < 22; ++j) out.charlas.push_back(Textura(charlas, j));
  // Lineas de subtitulo originales: 45 #AMT justo antes del banco de charlas (PAL 616-660,
  // 4 bpp con CLUT, una textura cada una; verificado con la ISO PAL). Una por entrada,
  // vacia si no decodifica, para conservar la numeracion de linea.
  if (banco >= 53) {
    for (int k = banco - 53; k <= banco - 9; ++k) {
      const std::vector<uint8_t> amt = afs.Entry(size_t(k));
      out.subtitulos.push_back(AmtN(amt) >= 1 ? Textura(amt, 0) : Imagen{});
    }
  }
  const std::vector<uint8_t> pantalla = afs.Entry(size_t(banco - 3));
  out.fondo = Textura(pantalla, 0);
  out.satan = Textura(pantalla, 1);
  out.logo = Textura(pantalla, 2);
  out.res.letrero = Textura(pantalla, 6);
  out.res.pulsa = Textura(pantalla, 5);
  for (int k = 0; k < 3; ++k) out.res.dificultad[k] = Textura(pantalla, 7 + k);
  out.res.barra = Textura(pantalla, 3);
  out.res.copyright = Textura(pantalla, 4);
  const std::vector<uint8_t> res = afs.Entry(size_t(banco - 1));
  out.res.letras[0] = Textura(res, 3);
  out.res.letras[1] = Textura(res, 4);
  out.res.tienes_peq = Textura(res, 20);
  out.res.cifras_peq = Textura(res, 23);
  out.res.clave = Textura(res, 25);
  out.res.tablon = Textura(res, 15);
  out.res.retadores = Textura(res, 16);
  out.res.cruz = Textura(res, 17);
  out.res.total = Textura(res, 18);
  out.res.ahora = Textura(res, 19);
  out.res.tienes = Textura(res, 21);
  out.res.cifras = Textura(res, 22);
  out.res.chibis = Textura(res, 24);
  out.res.estilo = Textura(res, 6);
  out.res.cara_satan = Textura(res, 7);
  for (int k = 0; k < 6; ++k) out.res.consejos[k] = Textura(res, k == 0 ? 8 : 9 + k);
  return true;
}

// ---- Voces de B1 (ADX_JP.AFS): ADX de CRI (4 bits, mono o estereo; como "mod center hd/gritos.py" adx_decode) ----
namespace {
std::vector<int16_t> Adx(const std::vector<uint8_t>& b, int& hz, bool estereo = false) {
  if (b.size() < 32 || b[0] != 0x80) return {};
  auto be32 = [&](size_t o) { return uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3]; };
  const size_t off = size_t(b[2] << 8 | b[3]) + 4, bs = b[5], ch = b[7];
  hz = int(be32(8));
  const uint32_t total = be32(12), cut = uint32_t(b[16] << 8 | b[17]);
  if (hz <= 0 || ch < 1 || ch > 2 || bs < 3) return {};
  const double z = std::cos(2 * 3.14159265358979 * cut / hz), a = std::sqrt(2.0) - z, bb = std::sqrt(2.0) - 1;
  const double c = (a - std::sqrt((a + bb) * (a - bb))) / bb;
  const int c1 = int(std::floor(c * 8192)), c2 = int(std::floor(c * c * -4096));
  const size_t spb = (bs - 2) * 2;
  std::vector<int16_t> out;
  const size_t meta = estereo ? 2 * size_t(total) : total;
  out.reserve(meta);
  int hist[2][2] = {};
  std::vector<int> s(spb * 2);
  for (size_t o = off; out.size() < meta && o + bs * ch <= b.size(); o += bs * ch) {
    for (size_t k = 0; k < ch; ++k) {
      const uint8_t* fr = &b[o + k * bs];
      const int scale = (fr[0] << 8 | fr[1]) + 1;
      int& h1 = hist[k][0];
      int& h2 = hist[k][1];
      for (size_t i = 0; i < spb; ++i) {
        int nib = (i & 1) ? fr[2 + i / 2] & 15 : fr[2 + i / 2] >> 4;
        if (nib >= 8) nib -= 16;
        const int v = std::clamp(nib * scale + ((c1 * h1 + c2 * h2) >> 12), -32768, 32767);
        s[k * spb + i] = v;
        h2 = h1;
        h1 = v;
      }
    }
    for (size_t i = 0; i < spb && out.size() < meta; ++i) {
      if (estereo) {   // intercalado L R (mono: el mismo en los dos)
        out.push_back(int16_t(s[i]));
        out.push_back(int16_t(ch == 2 ? s[spb + i] : s[i]));
      } else {
        out.push_back(int16_t(ch == 2 ? (s[i] + s[spb + i]) / 2 : s[i]));
      }
    }
  }
  return out;
}

std::mutex g_voz_mu;
std::vector<uint8_t> g_wav;          // lo que suena (PlaySound lo lee mientras suena)
std::atomic<uint32_t> g_voz_turno{0};
}  // namespace

// Decodificacion sin lanzar un hilo ni abrir un dispositivo. El reproductor
// de 1910 usa el total real de muestras como reloj y rechaza entradas cortadas.
std::vector<int16_t> LeerVoz1910(AfsPs2& afs, int entry, int esperado_hz, int esperado_n) {
  const auto b = afs.Entrada(size_t(entry));
  if (b.size() < 32 || b[0] != 0x80 || b[1] != 0x00 || b[4] != 3 || b[6] != 4) return {};
  auto be = [&](size_t i) { return uint32_t(b[i])<<24 | uint32_t(b[i+1])<<16 | uint32_t(b[i+2])<<8 | b[i+3]; };
  if (be(8) != uint32_t(esperado_hz) || be(12) != uint32_t(esperado_n)) return {};
  int hz = 0;
  return Adx(b,hz);
}

void CallarVozB1() {
  ++g_voz_turno;
#if REX_PLATFORM_WIN32
  std::lock_guard<std::mutex> lk(g_voz_mu);
  PlaySoundW(nullptr, nullptr, 0);
#endif
}

// ponytail: suena por winmm (PlaySound), aparte de la mezcla del juego: sigue el volumen general y el silencio del
// lanzador al empezar, no si cambian a mitad; el SDK no tiene entrada de PCM propio (haria falta mezclar en su
// callback de SDL). Solo Windows.
void OirVozB1(const std::filesystem::path& iso_path, std::vector<int> entradas, float volumen) {
  const uint32_t turno = ++g_voz_turno;
  std::thread([iso_path, entradas = std::move(entradas), volumen, turno] {
    Iso iso;
    Afs afs;
    const std::string p = iso.Open(iso_path) ? iso.Find("adx_jp.afs") : std::string();
    if (p.empty() || !afs.Open(iso, p)) return;
    std::vector<int16_t> pcm;
    int hz = 0, marca = -1;
    for (const int e : entradas) {
      if (e < 0) {   // -ms: la siguiente entra a esos ms del principio (los cuadros de B1), no tras medio segundo
        marca = -e;
        continue;
      }
      int h = 0;
      std::vector<int16_t> v = Adx(afs.Entry(size_t(e)), h);
      if (v.empty() || (hz && h != hz)) continue;
      hz = h;
      if (marca >= 0) pcm.resize(std::max(pcm.size(), size_t(int64_t(marca) * hz / 1000)), 0);
      else if (!pcm.empty()) pcm.insert(pcm.end(), size_t(hz) / 2, 0);   // medio segundo entre una y otra
      marca = -1;
      pcm.insert(pcm.end(), v.begin(), v.end());
    }
    std::string lista;
    for (const int e : entradas) lista += " " + std::to_string(e);
    REXLOG_INFO("dbz3 pasarela: voz de B1 (ADX_JP.AFS{}): {:.1f} s a {} Hz{}", lista, hz ? double(pcm.size()) / hz : 0.0,
                hz, volumen > 0 ? "" : " (sin sonido: silencio o volumen 0)");
    if (pcm.empty() || volumen <= 0 || turno != g_voz_turno.load()) return;
    for (int16_t& x : pcm) x = int16_t(std::clamp(int(float(x) * volumen), -32768, 32767));
    // WAV PCM 16 bits mono
    const uint32_t datos = uint32_t(pcm.size() * 2);
    std::vector<uint8_t> w(44 + datos);
    auto u32 = [&](size_t o, uint32_t v) { std::memcpy(&w[o], &v, 4); };
    auto u16 = [&](size_t o, uint16_t v) { std::memcpy(&w[o], &v, 2); };
    std::memcpy(&w[0], "RIFF", 4);
    u32(4, 36 + datos);
    std::memcpy(&w[8], "WAVEfmt ", 8);
    u32(16, 16);
    u16(20, 1);
    u16(22, 1);
    u32(24, uint32_t(hz));
    u32(28, uint32_t(hz) * 2);
    u16(32, 2);
    u16(34, 16);
    std::memcpy(&w[36], "data", 4);
    u32(40, datos);
    std::memcpy(&w[44], pcm.data(), datos);
#if REX_PLATFORM_WIN32
    std::lock_guard<std::mutex> lk(g_voz_mu);
    if (turno != g_voz_turno.load()) return;
    PlaySoundW(nullptr, nullptr, 0);   // suelta g_wav antes de cambiarlo
    g_wav = std::move(w);
    PlaySoundW(reinterpret_cast<LPCWSTR>(g_wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#endif
  }).detach();
}

// F5: un ADX de un AFS de la copia del jugador (IW: USR/ADX_CMN.AFS...) por su propio waveOut, para que varios se
// mezclen (filas del resultado y su musica) sin cortar la voz de PlaySound. CallarAdxPs2 corta los que suenan.
namespace {
std::atomic<uint32_t> g_adx_gen{0};
constexpr uint64_t kSlotNB006 = 0x4E42303036ull;
std::mutex g_adx_nb_mu;
iwsonido::Handle g_voz_nb = 0;
#if !REX_PLATFORM_WIN32
iwsonido::Reproductor& SalidaAdxGeneral() { static iwsonido::Reproductor s; return s; }
#endif
}
void OirAdxPs2(const std::filesystem::path& juego, const std::string& afs, int entrada, float volumen, bool voz_nb006) {
  if (entrada < 0 || (!voz_nb006 && volumen <= 0)) return;
  const uint32_t gen = g_adx_gen.load();
  std::thread([juego, afs, entrada, volumen, gen, voz_nb006] {
    AfsPs2 a;
    int hz = 0;
    std::vector<int16_t> pcm = a.Abrir(juego, afs) ? Adx(a.Entrada(size_t(entrada)), hz) : std::vector<int16_t>();
    REXLOG_INFO("dbz3 pasarela: ADX {} {}: {:.1f} s", afs, entrada, hz ? double(pcm.size()) / hz : 0.0);
    if (pcm.empty() || gen != g_adx_gen.load()) return;
    if (voz_nb006) {
      std::vector<int16_t> estereo;
      estereo.reserve(2 * pcm.size());
      for (auto x : pcm) { estereo.push_back(x); estereo.push_back(x); }
      std::lock_guard lk(g_adx_nb_mu);
      if (gen != g_adx_gen.load()) return;
      iwiop::ConfigurarSalidaLauncher();
      auto& s = iwsonido::Salida();
      iwsonido::Opciones o;
      o.canal = s.Mezcla().Slot(kSlotNB006);
      o.sustituir = false;  // si se abre la pausa durante la lectura, nace pausada
      g_voz_nb = s.Enviar(estereo, hz, std::move(o));
      if (g_voz_nb) REXLOG_INFO("dbz3 NB006 mezclador: ADX {} {} voz {} muestras {} Hz {}", afs, entrada, g_voz_nb, pcm.size(), hz);
      return;
    }
    for (int16_t& x : pcm) x = int16_t(std::clamp(int(float(x) * volumen), -32768, 32767));
#if REX_PLATFORM_WIN32
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = DWORD(hz);
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = DWORD(hz) * 2;
    HWAVEOUT wo = nullptr;
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return;
    WAVEHDR h{};
    h.lpData = reinterpret_cast<LPSTR>(pcm.data());
    h.dwBufferLength = DWORD(pcm.size() * 2);
    if (waveOutPrepareHeader(wo, &h, sizeof(h)) == MMSYSERR_NOERROR) {
      if (waveOutWrite(wo, &h, sizeof(h)) == MMSYSERR_NOERROR)
        while (!(h.dwFlags & WHDR_DONE) && gen == g_adx_gen.load()) Sleep(20);
      waveOutReset(wo);
      waveOutUnprepareHeader(wo, &h, sizeof(h));
    }
    waveOutClose(wo);
#else
    std::vector<int16_t> estereo;
    estereo.reserve(2 * pcm.size());
    for (auto x : pcm) { estereo.push_back(x); estereo.push_back(x); }
    std::lock_guard lk(g_adx_nb_mu);
    if (gen != g_adx_gen.load()) return;
    auto& s = SalidaAdxGeneral();
    iwsonido::Opciones o;
    o.canal = s.Mezcla().Slot(0x414458ull);
    o.sustituir = false;
    // El llamador ya entrego la ganancia absoluta. No multiplicarla otra vez.
    s.Enviar(estereo, hz, std::move(o));
#endif
  }).detach();
}
uint64_t MezclarAdxPs2(const std::filesystem::path& juego, const std::string& afs, int entrada,
                      float ganancia, uint64_t slot, bool notificar_fin) {
  AfsPs2 a;
  int hz = 0;
  auto pcm = entrada >= 0 && a.Abrir(juego, afs) ? Adx(a.Entrada(size_t(entrada)), hz, true) : std::vector<int16_t>{};
  auto& s = iwsonido::Salida();
  iwsonido::Opciones o;
  o.canal = s.Mezcla().Slot(slot);
  o.ganancia = ganancia;
  o.notificar_fin = notificar_fin;
  const auto h = s.Enviar(pcm, hz, o);
  if (h) REXLOG_INFO("dbz3 B2 mezclador: ADX {} {} voz {} cuadros {} Hz {} ganancia {:.3f}",
                    afs, entrada, h, pcm.size() / 2, hz, ganancia);
  else REXLOG_WARN("dbz3 B2 mezclador: ADX {} {} no disponible", afs, entrada);
  return h;
}

void CallarAdxPs2() {
  std::lock_guard lk(g_adx_nb_mu);
  ++g_adx_gen;
  iwsonido::Salida().Mezcla().PararSlot(kSlotNB006);
#if !REX_PLATFORM_WIN32
  SalidaAdxGeneral().Mezcla().PararSlot(0x414458ull);
#endif
  g_voz_nb = 0;
}

void PausarVocesNB006(bool pausa) {
  std::lock_guard lk(g_adx_nb_mu);
  auto& m = iwsonido::Salida().Mezcla();
  const auto c = m.Slot(kSlotNB006);
  if (c->pausa.exchange(pausa) == pausa) return;
  uint64_t cursor = 0;
  if (m.Posicion(g_voz_nb, cursor))
    REXLOG_INFO("dbz3 NB006 mezclador: {} voz {} cursor {}", pausa ? "pausa" : "reanuda", g_voz_nb, cursor);
}

void SonarEventoMapaIW(const std::filesystem::path& juego, uint32_t clave, int id, int extra) {
  static std::filesystem::path fuente;
  static std::map<int, iwiop::Voz> voces;
  if (fuente != juego) { voces.clear(); fuente = juego; }
  if (voces.empty()) {
    AfsPs2 a;
    if (!a.Abrir(juego, "DATA_CMN.AFS")) return;
    const auto banco = a.Entrada(1112);
    for (int i : {0x16, 0x19, 0x1A, 0x1B, 0x1C}) voces.emplace(i, iwiop::Leer(banco, i));
  }
  for (int i : {id, extra}) {
    const auto it = voces.find(i);
    if (it == voces.end()) continue;
    if (const auto h = iwiop::Oir(it->second))
      REXLOG_INFO("dbz3 iw mapa: evento {:#x} mezclador banco 2 secuencia {:#x} voz {} cuadros {}",
                  clave, i, h, it->second.pcm.size() / 2);
    else REXLOG_WARN("dbz3 iw mapa: sin audio DATA_CMN[1112] secuencia {:#x}", i);
  }
}

// Musica de los modos de PS2: la pista ADX entera en estereo y en bucle (WHDR_BEGINLOOP/ENDLOOP) hasta CallarMusicaPs2 o
// la siguiente. ponytail: bucle de la pista entera (sin los puntos de bucle de la cabecera ADX); add when one sounds wrong.
std::atomic<uint32_t> g_mus_gen{0};
namespace {
#if REX_PLATFORM_WIN32
// Una sola cabecera WinMM en bucle por pista. Cambiar la ganancia de ESA instancia no toca ni su cursor ni sus muestras.
struct BgmTablero {
  HWAVEOUT salida = nullptr;
  WAVEHDR cabecera{};
  std::vector<int16_t> pcm;
  int hz = 0;
  bool preparada = false;

  ~BgmTablero() {
    if (!salida) return;
    waveOutReset(salida);
    if (preparada) waveOutUnprepareHeader(salida, &cabecera, sizeof(cabecera));
    waveOutClose(salida);
  }
  bool Ganancia(float v) {
    const DWORD word = DWORD(std::lround(std::clamp(v, 0.0f, 1.0f) * 65535.0f));
    return waveOutSetVolume(salida, word | (word << 16)) == MMSYSERR_NOERROR;
  }
  bool Arrancar(float volumen) {
    if (hz <= 0 || pcm.empty() || pcm.size() > UINT32_MAX / sizeof(int16_t)) return false;
    const WAVEFORMATEX formato{WAVE_FORMAT_PCM, 2, DWORD(hz), DWORD(hz) * 4, 4, 16, 0};
    if (waveOutOpen(&salida, WAVE_MAPPER, &formato, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return false;
    if (!Ganancia(volumen)) return false;   // nunca enviar PCM si no se pudo aplicar el silencio inicial
    cabecera.lpData = reinterpret_cast<LPSTR>(pcm.data());
    cabecera.dwBufferLength = DWORD(pcm.size() * sizeof(int16_t));
    cabecera.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
    cabecera.dwLoops = 0xFFFFFFFFu;
    preparada = waveOutPrepareHeader(salida, &cabecera, sizeof(cabecera)) == MMSYSERR_NOERROR;
    return preparada && waveOutWrite(salida, &cabecera, sizeof(cabecera)) == MMSYSERR_NOERROR;
  }
  int64_t Posicion() const {
    MMTIME pos{};
    pos.wType = TIME_SAMPLES;
    if (waveOutGetPosition(salida, &pos, sizeof(pos)) != MMSYSERR_NOERROR) return -1;
    if (pos.wType == TIME_SAMPLES) return pos.u.sample;
    if (pos.wType == TIME_BYTES) return pos.u.cb / 4;
    return -1;
  }
};

class MusicaB2Pal {
 public:
  ~MusicaB2Pal() {
    {
      std::lock_guard lk(mu_);
      salir_ = true;
    }
    cv_.notify_one();
    if (lector_.joinable()) lector_.join();
  }

  void Cortar() {
    std::lock_guard lk(mu_);
    Reiniciar();
  }

  void Actualizar(const std::string& iso, int pista, float vol, float t) {
    // Prueba del cursor real, con ganancia cero desde antes del primer waveOutWrite.
    static const bool traza = std::getenv("DBZ3_TEST_B2_FUNDIDO") != nullptr;
    vol = std::isfinite(vol) ? std::clamp(vol, 0.0f, 1.0f) : 0.0f;
    std::lock_guard lk(mu_);
    if ((iso_ != iso && !iso_.empty()) || (!traza && vol <= 0.0f)) Reiniciar();
    if (iso.empty() || (!traza && vol <= 0.0f)) return;

    if (pista != destino_) {
      if (iso_.empty()) {
        if (pista < 0) return;
        iso_ = iso;
        ++g_mus_gen;   // el tablero toma el bus de musica compartido una sola vez
        if (!lector_.joinable()) lector_ = std::thread([this] { Leer(); });
      }
      const bool estable = actual_ == destino_;
      destino_ = pista;
      ++pedido_;
      preparada_.reset();
      lista_ = false;
      cv_.notify_one();
      if (estable) {
        campo_s_ = t;
        campos_ = 0;
        pos_ini_ = traza && canal_ ? canal_->Posicion() : -1;
        if (traza && canal_ && actual_ != pista)
          REXLOG_INFO("dbz3 pasarela: fundido PAL ADX_US.AFS {} -> {}: inicia cursor {} (serie {})",
                      actual_, pista, pos_ini_, serie_);
      }
    }
    if (iso_.empty()) return;

    // 0x245EC0: multiplicacion doble, conversion al float del EE y un paso por campo PAL.
    constexpr auto truncar = [](double x) {
      const float f = float(x);
      return std::abs(double(f)) > std::abs(x) ? std::nextafter(f, 0.0f) : f;
    };
    const bool cambia = actual_ != destino_;
    const int n = int(std::clamp((double(t) - campo_s_) * 50.0 + 0.0001, 0.0, 50.0));
    campo_s_ = n == 50 ? t : campo_s_ + n / 50.0;
    for (int i = 0; i < n; ++i) {
      if (cambia && !en_cero_) {
        ++campos_;
        factor_ = truncar(double(factor_) - truncar(0.015 * double(1.2f)));
        if (factor_ < 0.0f) {
          factor_ = 0.0f;
          en_cero_ = true;
          if (canal_) {
            canal_->Ganancia(0.0f);
            if (traza)
              REXLOG_INFO("dbz3 pasarela: fundido PAL ADX_US.AFS {} -> {}: bajada {} campos, cursor {} -> {} (serie {})",
                          actual_, destino_, campos_, pos_ini_, canal_->Posicion(), serie_);
            canal_.reset();
          }
          actual_ = -1;
          campos_ = 0;
          break;
        }
      } else if (!cambia && canal_ && factor_ < 1.0f) {
        ++campos_;
        factor_ = std::min(1.0f, truncar(double(factor_) + truncar(0.1 * double(1.2f))));
        if (traza && factor_ == 1.0f)
          REXLOG_INFO("dbz3 pasarela: fundido PAL ADX_US.AFS {}: subida {} campos (serie {})", actual_, campos_, serie_);
      }
    }
    if (en_cero_ && destino_ < 0) {
      // Como -2 -> -1 en el ELF: sin pista, con factor cero hasta la siguiente petición.
      return;
    }
    if (en_cero_ && lista_ && destino_ >= 0 && actual_ != destino_) {
      if (preparada_ && preparada_->Arrancar(0.0f)) {
        canal_ = std::move(preparada_);
        ++serie_;
        if (traza) REXLOG_INFO("dbz3 pasarela: fundido PAL ADX_US.AFS {}: arranque (serie {}, salida {:.2f})", destino_, serie_, vol);
      } else {
        REXLOG_WARN("dbz3 pasarela: no se pudo arrancar BGM PAL ADX_US.AFS {}", destino_);
        preparada_.reset();
      }
      actual_ = destino_;
      campo_s_ = t;
      campos_ = 0;
      en_cero_ = false;
      ganancia_ = 0.0f;
    }
    const float ganancia = vol * factor_;
    if (canal_ && ganancia_ != ganancia) {
      if (!canal_->Ganancia(ganancia)) {
        REXLOG_WARN("dbz3 pasarela: no se pudo ajustar la ganancia de BGM PAL {}", actual_);
        canal_.reset();
      }
      ganancia_ = ganancia;
    }
  }

 private:
  void Reiniciar() {
    if (iso_.empty()) return;
    ++pedido_;
    destino_ = actual_ = -1;
    iso_.clear();
    canal_.reset();
    preparada_.reset();
    lista_ = en_cero_ = false;
    factor_ = 1.0f;
    cv_.notify_one();
  }

  void Leer() {
    uint64_t leido = 0;
    std::unique_lock lk(mu_);
    for (;;) {
      cv_.wait(lk, [&] { return salir_ || pedido_ != leido; });
      if (salir_) return;
      leido = pedido_;
      if (destino_ < 0 || destino_ == actual_) continue;
      const std::string iso = iso_;
      const int pista = destino_;
      lk.unlock();
      auto dato = std::make_unique<BgmTablero>();
      AfsPs2 a;
      if (a.Abrir(iso, "ADX_US.AFS") && size_t(pista) < a.Cuantas())
        dato->pcm = Adx(a.Entrada(size_t(pista)), dato->hz, true);
      lk.lock();
      if (leido == pedido_) {
        preparada_ = std::move(dato);
        lista_ = true;
      }
    }
  }

  std::mutex mu_;
  std::condition_variable cv_;
  std::thread lector_;
  std::string iso_;
  uint64_t pedido_ = 0, serie_ = 0;
  int actual_ = -1, destino_ = -1, campos_ = 0;
  int64_t pos_ini_ = -1;
  bool salir_ = false, lista_ = false, en_cero_ = false;
  float factor_ = 1.0f, ganancia_ = 0;
  double campo_s_ = 0;
  std::unique_ptr<BgmTablero> canal_, preparada_;
};

MusicaB2Pal& BgmPal() {
  static MusicaB2Pal canal;
  return canal;
}
#endif
}  // namespace

void MusicaTableroPal(const std::string& iso, int destino, float volumen, float t) {
#if REX_PLATFORM_WIN32
  BgmPal().Actualizar(iso, destino, volumen, t);
#endif
}

void OirMusicaPs2(const std::filesystem::path& juego, const std::string& afs, int entrada, float volumen, float desde_s,
                 ObservadorPcm observar) {
#if REX_PLATFORM_WIN32
  BgmPal().Cortar();
#endif
  const uint32_t gen = ++g_mus_gen;
  // S5-A3: DBZ3_AUDIO_VERIFICA=1 decodifica la pista aunque este en silencio y apunta su RMS por segundo (la salida por winmm
  // no entra en el volcado del SDK; asi se comprueba con numeros que la pista suena y cuando empieza), sin reproducirla.
  static const bool verifica = std::getenv("DBZ3_AUDIO_VERIFICA") != nullptr;
  if (verifica) {
    std::thread([juego, afs, entrada, gen, observar = std::move(observar)] {
      AfsPs2 a;
      int hz = 0;
      const std::vector<int16_t> pcm = a.Abrir(juego, afs) ? Adx(a.Entrada(size_t(entrada)), hz, true) : std::vector<int16_t>();
      if (observar && gen == g_mus_gen.load()) observar(pcm, hz);
      std::string rms;
      for (int sg = 0; hz && sg < 12 && size_t(sg + 1) * size_t(hz) * 2 <= pcm.size(); ++sg) {
        double e = 0;
        for (size_t i = size_t(sg) * hz * 2; i < size_t(sg + 1) * hz * 2; ++i) e += double(pcm[i]) * pcm[i];
        rms += " " + std::to_string(int(std::sqrt(e / (2.0 * hz))));
      }
      REXLOG_INFO("dbz3 pasarela: VERIFICA musica {} {}: {:.1f} s a {} Hz, RMS por segundo:{} (gen {})", afs, entrada,
                  hz ? double(pcm.size()) / 2 / hz : 0.0, hz, rms, gen);
    }).detach();
    return;
  }
  if (volumen <= 0 && !observar) return;
  std::thread([juego, afs, entrada, volumen, gen, desde_s, observar = std::move(observar)] {
    AfsPs2 a;
    int hz = 0;
    std::vector<int16_t> pcm = a.Abrir(juego, afs) ? Adx(a.Entrada(size_t(entrada)), hz, true) : std::vector<int16_t>();
    if (desde_s > 0 && hz) pcm.erase(pcm.begin(), pcm.begin() + std::min(pcm.size(), size_t(desde_s * float(hz)) * 2));   // estereo: entra a mitad de pista (la llegada de la ronda 1 sigue a la previa)
    if (observar && gen == g_mus_gen.load()) observar(pcm, hz);
    if (volumen <= 0) return;
    REXLOG_INFO("dbz3 pasarela: musica {} {}: {:.1f} s", afs, entrada, hz ? double(pcm.size()) / 2 / hz : 0.0);
    if (pcm.empty() || gen != g_mus_gen.load()) return;
    for (int16_t& x : pcm) x = int16_t(std::clamp(int(float(x) * volumen), -32768, 32767));
#if REX_PLATFORM_WIN32
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = DWORD(hz);
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = DWORD(hz) * 4;
    HWAVEOUT wo = nullptr;
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return;
    WAVEHDR h{};
    h.lpData = reinterpret_cast<LPSTR>(pcm.data());
    h.dwBufferLength = DWORD(pcm.size() * 2);
    h.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
    h.dwLoops = 0xFFFFFFFFu;
    if (waveOutPrepareHeader(wo, &h, sizeof(h)) == MMSYSERR_NOERROR) {
      if (waveOutWrite(wo, &h, sizeof(h)) == MMSYSERR_NOERROR)
        while (!(h.dwFlags & WHDR_DONE) && gen == g_mus_gen.load()) Sleep(30);
      waveOutReset(wo);
      waveOutUnprepareHeader(wo, &h, sizeof(h));
    }
    waveOutClose(wo);
#endif
  }).detach();
}
void CallarMusicaPs2() {
  ++g_mus_gen;
#if REX_PLATFORM_WIN32
  BgmPal().Cortar();
#endif
}

// Efectos cortos de PS2 (R7 b2_sonido): banco Sony HD/BD. `cuerpo` = entrada del cuerpo PS-ADPCM (bloques VAG de 16 B), la
// siguiente = indice IECS ("VagiCEI": tabla de desplazamientos -> registros {inicio, 0xFF000000|frecuencia}). Un sonido por
// id; los de un mismo `tipo` se cortan entre si (la orden 75/76 de B2 manda el mensaje 9 antes del 7). ponytail: sin
// bucles VAG (flag 4) ni tono/volumen del chunk SetbCEI; add when un efecto suene mal.
namespace {
struct SonidoPs2 {
  std::vector<int16_t> pcm;
  int hz = 0;
};
std::mutex g_snd_mx;
std::map<std::tuple<std::string, std::string, int, int>, SonidoPs2> g_snd_cache;
std::atomic<uint32_t> g_snd_gen[8];   // por tipo
std::atomic<uint32_t> g_snd_todo{0};

std::vector<int16_t> Vag(const std::vector<uint8_t>& d, size_t ini, size_t tope) {
  static const int K[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
  std::vector<int16_t> out;
  int s1 = 0, s2 = 0;
  for (size_t o = ini; o + 16 <= std::min(tope, d.size()); o += 16) {
    const int pr = std::min<int>(d[o] >> 4, 4), sh = d[o] & 15;
    for (size_t j = 2; j < 16; ++j)
      for (int nib : {d[o + j] & 15, d[o + j] >> 4}) {
        int v = int16_t(nib << 12) >> sh;
        v = std::clamp(v + ((s1 * K[pr][0] + s2 * K[pr][1] + 32) >> 6), -32768, 32767);
        s2 = s1;
        s1 = v;
        out.push_back(int16_t(v));
      }
    if (d[o + 1] & 1) break;   // fin del sonido
  }
  return out;
}

bool CargarSonido(const std::filesystem::path& juego, const std::string& afs, int cuerpo, int id, SonidoPs2& r) {
  std::lock_guard<std::mutex> lk(g_snd_mx);
  const auto k = std::make_tuple(juego.string(), afs, cuerpo, id);
  if (auto it = g_snd_cache.find(k); it != g_snd_cache.end()) { r = it->second; return !r.pcm.empty(); }
  AfsPs2 a;
  if (!a.Abrir(juego, afs) || cuerpo < 0 || size_t(cuerpo) + 1 >= a.Cuantas()) return false;
  std::vector<uint8_t> body = a.Entrada(size_t(cuerpo)), x = a.Entrada(size_t(cuerpo) + 1);
  // IW (RESCATE IW-F07): el banco va en UNA entrada #AMB {hijo 0 = cuerpo PS-ADPCM, hijo 1 = indice IECS}; p. ej.
  // DATA_CMN 954 = banco 1 de efectos de los minijuegos (MinigameMovementsAudioEffects EU 0x302E50, 0x3BA).
  if (body.size() >= 0x40 && std::memcmp(body.data(), "#AMB", 4) == 0) {
    auto hijo = [&](size_t i) {
      uint32_t o = 0, n = 0;
      std::memcpy(&o, &body[0x20 + 0x10 * i], 4);
      std::memcpy(&n, &body[0x24 + 0x10 * i], 4);
      return size_t(o) + n <= body.size() ? std::vector<uint8_t>(body.begin() + o, body.begin() + o + n)
                                          : std::vector<uint8_t>{};
    };
    x = hijo(1);
    body = hijo(0);
  }
  auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= x.size()) std::memcpy(&v, &x[o], 4); return v; };
  size_t vi = 0;
  while (vi + 16 < x.size() && std::memcmp(&x[vi], "IECSigaV", 8) != 0) vi += 4;   // "VagiCEI" al reves
  SonidoPs2 s;
  if (vi + 16 < x.size() && id >= 0 && uint32_t(id) < u32(vi + 12)) {
    const size_t rec = vi + u32(vi + 16 + 4 * size_t(id));   // desplazamiento relativo al chunk
    const uint32_t ini = u32(rec), hz = u32(rec + 4) & 0xFFFF;
    size_t fin = body.size();   // hasta el siguiente inicio de la tabla
    for (uint32_t j = 0; j < u32(vi + 12); ++j) {
      const uint32_t e = u32(vi + u32(vi + 16 + 4 * size_t(j)));
      if (e > ini) fin = std::min<size_t>(fin, e);
    }
    s.pcm = Vag(body, ini, fin);
    s.hz = int(hz);
    REXLOG_INFO("dbz3 pasarela: sonido {} cuerpo {} id {}: {} Hz, {:.2f} s", afs, cuerpo, id, s.hz,
                s.hz ? double(s.pcm.size()) / s.hz : 0.0);
  }
  g_snd_cache[k] = s;
  r = std::move(s);
  return !r.pcm.empty() && r.hz > 0;
}
}  // namespace

void OirSonidoPs2(const std::filesystem::path& juego, const std::string& afs, int cuerpo, int id, int tipo, float volumen,
                  int periodo_ms, bool solo_decodificar) {
  tipo = std::clamp(tipo, 0, 7);
  const uint32_t gen = ++g_snd_gen[tipo], todo = g_snd_todo.load();
  std::thread([=] {
    SonidoPs2 s;
    if (!CargarSonido(juego, afs, cuerpo, id, s) || s.pcm.size() < 64 || volumen <= 0) return;   // 56 muestras = hueco
    if (solo_decodificar) return;   // prueba: decodifica y registra, sin abrir waveOut
    for (int16_t& x : s.pcm) x = int16_t(std::clamp(int(float(x) * volumen), -32768, 32767));
#if REX_PLATFORM_WIN32
    auto vivo = [&] { return gen == g_snd_gen[tipo].load() && todo == g_snd_todo.load(); };
    do {
      const DWORD t0 = GetTickCount();
      WAVEFORMATEX f{};
      f.wFormatTag = WAVE_FORMAT_PCM;
      f.nChannels = 1;
      f.nSamplesPerSec = DWORD(s.hz);
      f.wBitsPerSample = 16;
      f.nBlockAlign = 2;
      f.nAvgBytesPerSec = DWORD(s.hz) * 2;
      HWAVEOUT wo = nullptr;
      if (waveOutOpen(&wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return;
      WAVEHDR h{};
      h.lpData = reinterpret_cast<LPSTR>(s.pcm.data());
      h.dwBufferLength = DWORD(s.pcm.size() * 2);
      if (waveOutPrepareHeader(wo, &h, sizeof(h)) == MMSYSERR_NOERROR) {
      if (vivo() && waveOutWrite(wo, &h, sizeof(h)) == MMSYSERR_NOERROR) {
        if (std::getenv("DBZ3_TEST_B2PAN"))
          REXLOG_INFO("dbz3 B2 reproductor: SFX {} cuerpo {} id {} canal {} volumen {:.3f}", afs, cuerpo, id, tipo, volumen);
        while (!(h.dwFlags & WHDR_DONE) && vivo()) Sleep(10);
      }
        waveOutReset(wo);
        waveOutUnprepareHeader(wo, &h, sizeof(h));
      }
      waveOutClose(wo);
      while (periodo_ms > 0 && vivo() && int(GetTickCount() - t0) < periodo_ms) Sleep(10);
    } while (periodo_ms > 0 && vivo());
#endif
  }).detach();
}
void CallarSonidosPs2() { ++g_snd_todo; }

// ---- Infinite World (ficha 02 C): textos de las misiones ----
// DATA_USA.AFS de IW (USA): desde la entrada 132, un #AMB por mision [#AMT descripcion, #AMT titulo] en el orden del
// juego (132 "Training No.1"... 142 "Defeat Raditz!"... 174 "Endure Gohan's attacks!"; medido 2026-10-15 con
// E:/DBZ3HD_trabajo/campanas/iw_titulos.py). Vale una carpeta extraida (USR/DATA_USA.AFS) o la ISO.
// G01-iw-iso B-03 (studies 2): fuente de un juego de PS2 en ps2_games. Antes ganaba la ruta destino que ordenara
// antes (alfabetico) aunque el jugador hubiera elegido otra con "Elegir ISO" (.ruta). Orden ahora:
//   1) .ruta con destino existente (la copia elegida; si hay varias, nombre alfabetico)
//   2) carpeta extraida (alfabetico)
//   3) ISO (alfabetico)
// El mismo criterio esta en mod center hd/iso.py (find_game) para que runtime y Kit lean la misma copia.
std::filesystem::path ElegirFuente(const std::filesystem::path& d, const std::string& clave) {
  std::error_code ec;
  const std::string c = Lower(clave);
  std::vector<std::filesystem::path> rutas, carpetas, isos;
  for (const auto& e : std::filesystem::directory_iterator(d, ec)) {
    const std::string n = Lower(e.path().filename().string());
    if (n.find(c) == std::string::npos) continue;
    if (EsRuta(n)) {
      if (const auto p = Destino(e.path()); !p.empty()) rutas.push_back(p);
    } else if (e.is_directory(ec)) {
      carpetas.push_back(e.path());
    } else if (n.size() > 4 && n.compare(n.size() - 4, 4, ".iso") == 0) {
      isos.push_back(e.path());
    }
  }
  auto orden = [](const std::filesystem::path& a, const std::filesystem::path& b) {
    return Lower(a.string()) < Lower(b.string());
  };
  for (auto* v : {&rutas, &carpetas, &isos}) {
    std::sort(v->begin(), v->end(), orden);
    if (!v->empty()) return v->front();
  }
  return {};
}

std::filesystem::path BuscarIW() {
  std::vector<std::filesystem::path> dirs;
  dirs.push_back(CarpetaPs2());
  for (const auto& d : dirs) {
    if (const auto p = ElegirFuente(d, "infinite world"); !p.empty()) return p;
  }
  return {};
}

bool LeerMisionesIW(const std::filesystem::path& iw, const std::vector<int>& numeros, DatosIW& out, std::string& error) {
  out = DatosIW{};
  out.origen = iw.filename().string();
  // lector de DATA_USA.AFS: fichero de la carpeta o de la ISO
  Iso iso;
  std::ifstream f;
  std::string en_iso;
  std::error_code ec;
  // G01-iw-iso B-06: mismo orden que AfsPs2::Abrir (idioma del jugador -> ENG -> USA)
  const std::vector<std::string> packs = AfsIwPreferidos("data_usa.afs");
  if (std::filesystem::is_directory(iw, ec)) {
    for (const std::string& nombre : packs) {
      for (const auto& e : std::filesystem::recursive_directory_iterator(iw, ec)) {
        if (Lower(e.path().filename().string()) == nombre) {
          f.open(e.path(), std::ios::binary);
          break;
        }
      }
      if (f.is_open()) break;
    }
  } else if (iso.Open(iw)) {
    for (const std::string& nombre : packs) {
      if (!(en_iso = iso.Find(nombre)).empty()) break;
    }
  }
  auto leer = [&](uint64_t off, uint32_t n) -> std::vector<uint8_t> {
    if (!en_iso.empty()) return iso.ReadFile(en_iso, off, n);
    std::vector<uint8_t> b(n);
    f.clear();
    f.seekg(std::streamoff(off));
    f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
    b.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
    return b;
  };
  if (en_iso.empty() && !f) {
    std::string nombres;
    for (const std::string& n : packs) nombres += (nombres.empty() ? "" : "/") + n;
    error = "sin DATA_USA/ENG/SPN/FRA/GER/ITA (" + nombres + ") en " + iw.string();
    return false;
  }
  const std::vector<uint8_t> h = leer(0, 8);
  if (h.size() < 8 || std::memcmp(h.data(), "AFS", 3) != 0) {
    error = "AFS de textos de IW no valido";
    return false;
  }
  const uint32_t n = std::min<uint32_t>(U32(h, 4), 65536);
  const std::vector<uint8_t> tab = leer(8, 8 * n);
  for (const int m : numeros) {
    MisionIW mi;
    mi.numero = m;
    const uint32_t k = 132u + uint32_t(m);
    if (k < n && 8 * k + 8 <= tab.size()) {
      const std::vector<uint8_t> amb = leer(U32(tab, 8 * k), U32(tab, 8 * k + 4));
      if (amb.size() >= 0x20 && std::memcmp(amb.data(), "#AMB", 4) == 0 && U32(amb, 0x10) == 2) {
        const uint32_t t = U32(amb, 0x14);
        auto hijo = [&](uint32_t c) {
          const uint32_t o = U32(amb, t + 16 * c), sz = U32(amb, t + 16 * c + 4);
          return o + sz <= amb.size() ? std::vector<uint8_t>(amb.begin() + o, amb.begin() + o + sz) : std::vector<uint8_t>();
        };
        const std::vector<uint8_t> desc = hijo(0), tit = hijo(1);
        if (AmtN(desc) >= 1) mi.texto = Textura(desc, 0);
        if (AmtN(tit) >= 1) mi.titulo = Textura(tit, 0);
      }
    }
    out.misiones.push_back(std::move(mi));
  }
  return true;
}

// ---- Lectura generica de los juegos de PS2 del jugador (B1, B2, IW): ISO o carpeta extraida ----
struct AfsPs2::Impl {
  Iso iso;
  std::ifstream f;
  std::string en_iso;
  std::vector<std::pair<uint32_t, uint32_t>> tab;
  std::vector<uint8_t> Leer(uint64_t off, uint32_t n) {
    if (!en_iso.empty()) return iso.ReadFile(en_iso, off, n);
    std::vector<uint8_t> b(n);
    f.clear();
    f.seekg(std::streamoff(off));
    f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
    b.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
    return b;
  }
};

bool AfsPs2::Abrir(const std::filesystem::path& juego, const std::string& afs) {
  // G01-iw-iso B-06: IW europeo (SLES_553.47) trae DATA_ENG/FRA/GER/ITA/SPN. Se pide el del idioma del jugador y
  // se cae a ENG y luego a USA, sin fijar DATA_ENG. Los demas AFS (B1/B2/CMN/ADX) no pasan por aqui.
  const std::string n = Lower(afs);
  if (n != "data_usa.afs" && n != "data_eng.afs") return AbrirUna(juego, afs);
  for (const std::string& nombre : AfsIwPreferidos(afs)) {
    if (AbrirUna(juego, nombre)) {
      if (nombre != n) REXLOG_INFO("dbz3 ps2: {} usa {} (idioma {})", n, nombre, dbz3::settings::Language());
      return true;
    }
  }
  return false;
}

bool AfsPs2::AbrirUna(const std::filesystem::path& juego, const std::string& afs) {
  auto d = std::make_shared<Impl>();
  std::error_code ec;
  const std::string nombre = Lower(afs);
  if (std::filesystem::is_directory(juego, ec)) {
    // 30/11 (arranque lento): sin tope, si `juego` era la raiz de datos (sin us/) recorria toda la copia (221 000
    // entradas con mods_respaldo) hasta 7 veces, una por nombre de AFS, al montar el menu rapido: 40-180 s parado.
    // Los AFS de un juego extraido estan a 1-2 niveles (USR/ADX_CMN.AFS); 3 niveles bastan.
    for (auto it = std::filesystem::recursive_directory_iterator(juego, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
      if (it.depth() >= 2) it.disable_recursion_pending();
      if (Lower(it->path().filename().string()) == nombre) {
        d->f.open(it->path(), std::ios::binary);
        break;
      }
    }
    if (!d->f) return false;
  } else if (!d->iso.Open(juego) || (d->en_iso = d->iso.Find(nombre)).empty()) {
    return false;
  }
  const std::vector<uint8_t> h = d->Leer(0, 8);
  if (h.size() < 8 || std::memcmp(h.data(), "AFS", 3) != 0) return false;
  const uint32_t n = std::min<uint32_t>(U32(h, 4), 65536);
  const std::vector<uint8_t> t = d->Leer(8, 8 * n);
  for (uint32_t k = 0; 8 * k + 8 <= t.size(); ++k) d->tab.push_back({U32(t, 8 * k), U32(t, 8 * k + 4)});
  if (d->tab.empty()) return false;
  d_ = std::move(d);
  return true;
}
size_t AfsPs2::Cuantas() const { return d_ ? d_->tab.size() : 0; }
std::vector<uint8_t> AfsPs2::Entrada(size_t k, uint32_t n) {
  if (!d_ || k >= d_->tab.size() || !d_->tab[k].second) return {};
  return d_->Leer(d_->tab[k].first, std::min(n, d_->tab[k].second));
}

std::vector<uint8_t> HijoAmb(const std::vector<uint8_t>& amb, uint32_t c) {
  if (amb.size() < 0x20 || std::memcmp(amb.data(), "#AMB", 4) != 0 || c >= U32(amb, 0x10)) return {};
  const uint32_t t = U32(amb, 0x14);
  if (size_t(t) + 16 * (c + 1) > amb.size()) return {};
  const uint32_t o = U32(amb, t + 16 * c), sz = U32(amb, t + 16 * c + 4);
  return size_t(o) + sz <= amb.size() ? std::vector<uint8_t>(amb.begin() + o, amb.begin() + o + sz) : std::vector<uint8_t>();
}
int CuantasAmt(const std::vector<uint8_t>& amt) { return AmtN(amt); }
Imagen TexturaAmt(const std::vector<uint8_t>& amt, int j) { return AmtN(amt) > 0 ? Textura(amt, j) : Imagen{}; }

std::filesystem::path BuscarJuego(const std::string& clave) {
  const std::filesystem::path d = CarpetaPs2();
  return ElegirFuente(d, clave);   // G01-iw-iso B-03: .ruta elegido > carpeta > ISO
}

static const char* const kRutaPs2[6] = {"Dragon Ball Z Budokai 1.ruta", "Dragon Ball Z Budokai 2.ruta",
                                        "Dragon Ball Z Infinite World.ruta", "Dragon Ball Z Shin Budokai.ruta",
                                        "Dragon Ball Z Shin Budokai Another Road.ruta",
                                        "Dragon Ball Z Budokai Tenkaichi 3.ruta"};   // 5: la lee t3_audio.py

// 30/10 (issue #57, "no detecta Another Road", ISO USA y EU): antes solo valia el nombre del archivo con "another road"
// (la europea se llama "Shin Budokai 2") y, con las dos elegidas, el .ruta de Another Road casaba tambien con "shin
// budokai" y ordenaba antes que el de Shin Budokai. Ahora: el .ruta elegido para ESE juego > nombre > contenido
// (UMD_DATA.BIN: ULUS-10081 Shin Budokai, ULUS-10234 Another Road; PARAM.SFO: titulo). -> 3, 4 o -1.
static int JuegoPsp(const std::filesystem::path& p) {
  static std::mutex mu;
  static std::map<std::string, std::pair<int64_t, int>> cache;   // ruta -> (tamano, juego): IsoPs2 se llama a menudo
  std::error_code ec;
  const int64_t tam = int64_t(std::filesystem::file_size(p, ec));
  const std::string clave = p.string();
  {
    std::lock_guard<std::mutex> lk(mu);
    if (auto it = cache.find(clave); it != cache.end() && it->second.first == tam) return it->second.second;
  }
  const std::string n = Lower(p.filename().string());
  int j = -1;
  if (n.find("another") != std::string::npos || n.find("shin budokai 2") != std::string::npos) j = 4;
  else if (n.find("shin budokai") != std::string::npos) j = 3;
  if (j < 0) {
    Iso iso;
    std::string t;
    if (iso.Open(p)) {
      for (const char* f : {"umd_data.bin", "psp_game/param.sfo"}) {
        const std::string r = iso.Find(f);
        if (r.empty()) continue;
        const std::vector<uint8_t> b = iso.ReadFile(r, 0, 2048);
        t += Lower(std::string(b.begin(), b.end()));
      }
    }
    if (t.find("ulus-10234") != std::string::npos || t.find("another road") != std::string::npos ||
        t.find("budokai 2") != std::string::npos)
      j = 4;
    else if (t.find("ulus-10081") != std::string::npos || t.find("shin budokai") != std::string::npos)
      j = 3;
  }
  std::lock_guard<std::mutex> lk(mu);
  cache[clave] = {tam, j};
  return j;
}

static std::filesystem::path BuscarPsp(int juego) {
  const std::filesystem::path d = CarpetaPs2();
  std::error_code ec;
  if (std::filesystem::exists(d / kRutaPs2[juego], ec)) {   // la ISO que el jugador eligio para este juego
    if (const auto p = Destino(d / kRutaPs2[juego]); !p.empty()) return p;
  }
  std::vector<std::filesystem::path> isos;
  for (const auto& e : std::filesystem::directory_iterator(d, ec)) {
    const std::string n = Lower(e.path().filename().string());
    if (e.is_regular_file(ec) && n.size() > 4 && n.compare(n.size() - 4, 4, ".iso") == 0) isos.push_back(e.path());
  }
  std::sort(isos.begin(), isos.end());
  for (const auto& p : isos) {
    if (JuegoPsp(p) == juego) return p;
  }
  return {};
}

std::filesystem::path IsoPs2(int juego) {
  if (juego == 5) return BuscarJuego("tenkaichi 3");
  if (juego == 3 || juego == 4) return BuscarPsp(juego);
  return juego == 0 ? BuscarIsoB1() : juego == 1 ? BuscarJuego("budokai 2") : BuscarIW();
}

// Serie del SYSTEM.CNF (BOOT2 = cdrom0:\SLES_518.39;1 -> "sles_518.39"), vacia si no es una ISO de PS2 legible.
std::string SeriePs2(const std::filesystem::path& p) {
  Iso iso;
  if (!iso.Open(p)) return {};
  const std::string cnf = iso.Find("system.cnf");
  if (cnf.empty()) return "?";
  const std::vector<uint8_t> b = iso.ReadFile(cnf, 0, 512);
  std::string s = Lower(std::string(b.begin(), b.end()));
  const size_t i = s.find("cdrom0:");
  if (i == std::string::npos) return "?";
  size_t j = i + 7;
  while (j < s.size() && (s[j] == '\\' || s[j] == '/')) ++j;
  size_t k = j;
  while (k < s.size() && s[k] != ';' && s[k] != '\r' && s[k] != '\n') ++k;
  return s.substr(j, k - j);
}

std::string RegistrarIsoPs2(int juego, const std::filesystem::path& iso) {
  // G01-iw-iso B-02 (studies 2): series conocidas de las copias medidas. SLES_553.47 es el IW europeo; sin ella se
  // podia registrar una ISO de IW en el slot de B1/B2 (y al reves) porque solo se avisaba de "otra region".
  static const struct { int juego; const char* serie; } kSeries[] = {
      {0, "sles_512.33"},   // Budokai 1 EU
      {1, "sles_518.39"},   // Budokai 2 EU
      {1, "slus_207.79"},   // Budokai 2 USA
      {2, "slus_218.42"},   // Infinite World USA
      {2, "sles_553.47"},   // Infinite World EU
      {5, "sles_549.45"},   // Tenkaichi 3 EU
      {5, "slus_216.78"},   // Tenkaichi 3 USA
  };
  static const char* const kNombre[6] = {"Budokai 1", "Budokai 2", "Infinite World", "Shin Budokai",
                                         "Shin Budokai: Another Road", "Budokai Tenkaichi 3"};
  const std::string s = SeriePs2(iso);
  if (s.empty())
    return T::T("Ese archivo no es una ISO legible.", "That file is not a readable ISO.");
  if ((juego == 3 || juego == 4) && s != "?")   // las ISO de PSP no traen SYSTEM.CNF
    return T::T("Esa es una ISO de PlayStation 2; aquí hace falta la de PSP.", "That is a PlayStation 2 ISO; the PSP one is needed here.");
  bool conocida = false;
  for (const auto& k : kSeries) {
    if (s != k.serie) continue;
    if (k.juego != juego) {
      return std::string(T::T("Esa ISO es de ", "That ISO is ")) + kNombre[k.juego] + T::T(", no de ", ", not ") +
             kNombre[juego] + ".";
    }
    conocida = true;
  }
  if (!conocida) REXLOG_INFO("dbz3 ps2: {} con serie {} (otra region?): se acepta", kNombre[juego], s);
  const std::filesystem::path d = CarpetaPs2();
  std::error_code ec;
  std::filesystem::create_directories(d, ec);
  std::ofstream f(d / kRutaPs2[juego], std::ios::binary | std::ios::trunc);
  f << dbz3::launcher::PathUtf8(std::filesystem::absolute(iso, ec));
  f.close();
  if (f.fail()) return T::T("No se pudo guardar la eleccion (carpeta ps2_games).", "Could not save the choice (ps2_games folder).");
  REXLOG_INFO("dbz3 ps2: {} -> {} (serie {})", kNombre[juego], iso.string(), s);
  return {};
}

namespace {
std::atomic<bool> g_eligiendo{false};
std::mutex g_eleccion_mu;
std::string g_eleccion;
}  // namespace

void ElegirIsoPs2EnSegundoPlano(int juego) {
  // pruebas automaticas (tools/pruebas.py pone DBZ3_NO_DIALOGS): sin ventana de elegir ISO encima del escritorio
  if (std::getenv("DBZ3_NO_DIALOGS")) {
    REXLOG_INFO("dbz3 ps2: falta la ISO del juego {}; dialogo omitido en pruebas", juego);
    return;
  }
  if (g_eligiendo.exchange(true)) return;
  std::thread([juego] {
    const std::string r = ElegirIsoPs2(juego);
    {
      std::lock_guard<std::mutex> lk(g_eleccion_mu);
      g_eleccion = r == "-" ? std::string()
                   : r.empty() ? std::string(T::T("¡Listo! Ya puedes jugarlo.", "Done! You can play it now."))
                               : r;
    }
    g_eligiendo = false;
  }).detach();
}

std::string AvisoEleccionPs2() {
  if (g_eligiendo) {
    return T::T("Elige la ISO en la ventana que se ha abierto (si no la ves, mira la barra de tareas).",
                "Pick the ISO in the window that just opened (if you can't see it, check the taskbar).");
  }
  std::lock_guard<std::mutex> lk(g_eleccion_mu);
  return g_eleccion;
}

std::string ElegirIsoPs2(int juego) {
  static const char* const kDesc[6] = {"Dragon Ball Z Budokai (PS2) .iso", "Dragon Ball Z Budokai 2 (PS2) .iso",
                                       "Dragon Ball Z Infinite World (PS2) .iso", "Dragon Ball Z Shin Budokai (PSP) .iso",
                                       "Dragon Ball Z Shin Budokai Another Road (PSP) .iso",
                                       "Dragon Ball Z Budokai Tenkaichi 3 (PS2) .iso"};
  std::string out;
  if (!dbz3::launcher::PickFileDialog(out, kDesc[juego], "*.iso")) return "-";
  return RegistrarIsoPs2(juego, std::filesystem::u8path(out));
}

}  // namespace dbz3::pasarela
