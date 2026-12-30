// Los mods montados no necesitan haber pasado por «Vista previa» del kit.
// El banco de iconos es el de la propia rueda: roster_build.py, entrada 2027.
#include <rex/system/lzx.h>

namespace dbz3::ingame::rueda_alt {
namespace {
using Icono = std::array<int32_t, 5>;

class AtlasRueda {
  static uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) * 256 + p[1]; }
  static uint32_t Be32(const uint8_t* p) { return (Be16(p) << 16) | Be16(p+2); }

  // El override es un geom.bin suelto, no un AFS. Igual que native_ui::ReadEntry,
  // compactar las tramas XMem antes de llamar al descompresor del SDK.
  static std::vector<uint8_t> Leer(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return {};
    const auto bytes = std::streamoff(f.tellg());
    if (bytes < 48 || bytes > (256ll << 20)) return {};
    std::vector<uint8_t> raw(static_cast<size_t>(bytes));
    if (!f.seekg(0).read(reinterpret_cast<char*>(raw.data()), bytes)) return {};
    if (Be32(raw.data()) != 0x0FF512EE) return raw;
    const auto window = Be32(&raw[16]), size = Be32(&raw[28]);
    if (Be32(&raw[24]) || !size || size > (512u << 20) || window < 32768 ||
        window > (1u << 21) || (window & (window-1))) return {};
    // xbcompress /N:2048 reinicia LZX cada +0x28 bytes de salida. La tabla
    // ampliada está al FINAL del último bloque, no en la primera ventana.
    const size_t parte = Be32(&raw[40]);
    std::vector<uint8_t> out(size);
    size_t dst = 0, escritos = 0;
    bool bloques = parte != 0;
    for (size_t p = 48; p+4 <= raw.size();) {
      const auto bytes_bloque = Be32(&raw[p]);
      if (!bytes_bloque) break;
      p += 4;
      const size_t inicio = dst, fin = p + bytes_bloque;
      if (fin > raw.size()) return {};
      while (p+2 <= fin) {
        const int cabecera = raw[p] == 255 ? 5 : 2;
        if (p+cabecera > fin) return {};
        p += cabecera;
        const size_t n = Be16(&raw[p-2]);
        if (!n) break;
        if (p+n > fin) return {};
        std::memmove(raw.data()+dst, raw.data()+p, n);
        dst += n; p += n;
      }
      const size_t n = std::min(parte, out.size()-escritos);
      if (bloques && n && dst > inicio &&
          !lzx_decompress(raw.data()+inicio, dst-inicio, out.data()+escritos, n, window, nullptr, 0))
        escritos += n;
      else bloques = false;
      p = fin;
    }
    if (!dst) return {};
    if (bloques && escritos == out.size()) return out;
    // Compatibilidad con entradas de flujo continuo.
    if (lzx_decompress(raw.data(), dst, out.data(), out.size(), window, nullptr, 0)) return {};
    return out;
  }

  struct Hoja { double escala; std::vector<uint8_t> dds; };
  std::unordered_map<int, Hoja> hojas;
  bool leido = false;
  int actual = -1;
  native_ui::Image imagen;

  void Indexar(const std::vector<uint8_t>& b) {
    // Conservar sólo los DDS de iconos y rótulos, no los retratos grandes. No se
    // decodifica una hoja hasta que alguien pide un recorte de ella.
    constexpr std::string_view magic = "#AZT";
    const auto it = std::search(b.begin(), b.end(), magic.begin(), magic.end());
    if (b.end()-it < 24) return;
    const auto* z = &*it;
    const size_t largo = b.end()-it, n = Be32(z+16), tabla = Be32(z+20);
    if (tabla+4*n > largo) return;
    for (const auto& m : roster::WheelExtras()) for (const int t : {int(m.cell.icon[0]), int(m.cell.name[0])}) {
      if (size_t(t) >= n || hojas.count(t)) continue;
      const size_t o = Be32(z+tabla+4*t);
      if (o+28 > largo) continue;
      const size_t at = Be32(z+o+20), bytes = Be32(z+o+24);
      const auto hd = Be16(z+o+8), logico = Be16(z+o+16);
      if (at+bytes > largo || !hd || !logico || bytes < 128 || bytes > (8u << 20) ||
          hd > 1024 || Be16(z+o+10) > 1024) continue;
      hojas.emplace(t, Hoja{double(hd)/logico, std::vector<uint8_t>(z+at, z+at+bytes)});
    }
  }
 public:
  native_ui::Image Recorte(const std::filesystem::path& mods, const Icono& r, bool rotulo=false) {
    if (r[0] >= roster::kWheelDisk) {
      if (rotulo) {
        auto letra = roster::WheelNameRGBA(r[0]);
        const int w = int(letra.size() / (48*4));
        if (w) return {w, 48, std::move(letra)};
        return {};
      }
      auto rgba = roster::WheelIconRGBA(r[0]);
      if (rgba.size() == 84*84*4) return {84, 84, std::move(rgba)};
      return {};
    }
    if (r[0] < 0 || r[1] < 0 || r[2] < 0 || r[3] <= r[1] || r[4] <= r[2]) return {};
    if (!leido) {
      leido = true;
      const auto dir = mods / "_roster" / "us";
      for (const auto* afs : {"data_usi.afs", "data_eng.afs"}) {
        Indexar(Leer(dir / afs / "2027" / "geom.bin"));
        if (!hojas.empty()) break;
      }
    }
    const auto it = hojas.find(r[0]);
    if (it == hojas.end()) return {};
    const auto& hoja = it->second;
    if (actual != r[0]) {
      actual = -1;
      if (!native_ui::DecodificarDds(hoja.dds, imagen)) return {};
      actual = r[0];
    }
    // Packer coloca las caras FUERA del marco lógico (384x464) con la misma
    // escala en ambos ejes. El límite es el DDS (1024x1024), no el marco.
    auto px = [&](int v) { return std::llround(v*hoja.escala); };
    const auto x = px(r[1]), y = px(r[2]);
    const auto ancho = px(r[3]-r[1]), alto = px(r[4]-r[2]);
    if (ancho < 1 || alto < 1 || ancho > 512 || alto > 512 || x+ancho > imagen.w || y+alto > imagen.h) return {};
    const int w = int(ancho), h = int(alto);
    native_ui::Image out{w,h,std::vector<uint8_t>(4*w*h)};
    for (int j=0; j<h; ++j)
      std::memcpy(&out.rgba[4*w*j], &imagen.rgba[4*((y+j)*imagen.w+x)], 4*w);
    return out;
  }
};
}  // namespace
}  // namespace dbz3::ingame::rueda_alt
