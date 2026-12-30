// B2TZ guarda el atlas PAL en FX00 y su conversion DXT3 en FXHD. PAL
// 218E00/1371D0 toma el color de la particula y las UV de la hoja; el alfa
// de la CLUT no pasa por los 4 bits de BC2. Reconstruir solo el hijo 0
// antes de reubicar el AMB; los arboles ACE conservan sus offsets internos.
static std::vector<uint8_t> B2BancoSinPerdida(const b2::Recurso& r) {
  const auto ps = r.Bloque(4), hd = r.Bloque(10);
  const uint32_t n = hd.U(16, true);
  if ((r.grupo != 2 && r.grupo != 7) || !n || n > 640 || ps.U(16) != n ||
      !ps.Rango(32, 16 * n) || !hd.Rango(32, 16 * n) || ps.U(20) != 32 || hd.U(20, true) != 32 ||
      std::memcmp(ps.p, "#AMB", 4) || std::memcmp(hd.p, "#AMB", 4)) return {};
  const uint32_t a = ps.U(32), na = ps.U(36), z = hd.U(32, true), nz = hd.U(36, true);
  if (a < 32 + 16 * n || z < 32 + 16 * n || na < 32 || nz < 32 || na > 256 * 1024 ||
      !ps.Rango(a, na) || !hd.Rango(z, nz) || std::memcmp(ps.p + a, "#AMT", 4) ||
      std::memcmp(hd.p + z, "#AZT", 4)) return {};
  const b2::Vista amt{ps.p + a, na}, azt{hd.p + z, nz};
  const uint32_t hojas = amt.U(16), indice = 32 + 4 * hojas;
  if (hojas != (r.grupo == 2 ? 10u : 11u) || azt.U(16, true) != hojas || amt.U(20) != 32 ||
      azt.U(20, true) != 32 || !amt.Rango(32, 4 * hojas)) return {};
  const uint32_t cab = (indice + 48 * hojas + 31) & ~31u;
  if (!azt.Rango(0, cab)) return {};
  std::vector<uint8_t> fuente(amt.p, amt.p + na), out(hd.p, hd.p + z + cab);
  auto be = [&](size_t p, uint32_t v) {
    for (unsigned j = 0; j < 4; ++j) out[p + j] = uint8_t(v >> (24 - 8 * j));
  };
  for (uint32_t i = 0; i < hojas; ++i) {
    const uint32_t e = amt.U(32 + 4 * i), t = azt.U(32 + 4 * i, true);
    if (e < indice || !amt.Rango(e, 48) || t != indice + 48 * i || amt.U(e) != i || azt.U(t, true) != i) return {};
    const uint32_t psm = amt.U(e + 8), w = amt.U(e + 16) & 65535, h = amt.U(e + 16) >> 16;
    const uint32_t bytes = w * h / (psm == 20 ? 2 : 1), pal = psm == 20 ? 64 : 1024;
    if ((psm != 19 && psm != 20) || !w || !h || w > 128 || h > 128 || (w | h) % 4 ||
        azt.U(t + 16, true) != ((w << 16) | h) || amt.U(e + 24) < bytes || amt.U(e + 40) != pal ||
        !amt.Rango(amt.U(e + 20), 32 + bytes) || !amt.Rango(amt.U(e + 36), 32 + pal)) return {};
    auto imagen = dbz3::pasarela::TexturaAmt(fuente, int(i));
    if (imagen.rgba.size() != w * h * 4) return {};
    be(z + t + 20, uint32_t(out.size() - z));
    be(z + t + 24, 128 + w * h * 4);
    // DDS BGRA8 como el nativo (png2pic.py), cabecera little endian.
    std::array<uint32_t, 32> dds{0x20534444, 124, 0x1007, h, w, w * 4};
    dds[19] = 32; dds[20] = 0x41; dds[22] = 32;
    dds[23] = 0xff0000; dds[24] = 0xff00; dds[25] = 0xff; dds[26] = 0xff000000; dds[27] = 0x1000;
    for (uint32_t v : dds) for (unsigned j = 0; j < 4; ++j) out.push_back(uint8_t(v >> (8 * j)));
    auto& p = imagen.rgba;
    for (size_t j = 0; j < p.size(); j += 4) std::swap(p[j], p[j + 2]);
    out.insert(out.end(), p.begin(), p.end());
  }
  const uint32_t tam = uint32_t(out.size() - z);
  if (tam < nz || (tam - nz) % 32) return {};
  be(z + 28, b2::Crc32({out.data() + z + cab, tam - cab}));
  be(36, tam);
  for (uint32_t i = 1; i < n; ++i) {
    const uint32_t p = 32 + 16 * i, inicio = hd.U(p, true), largo = hd.U(p + 4, true);
    if (!inicio && !largo) continue;
    if (inicio < z + nz || !hd.Rango(inicio, largo)) return {};
    be(p, inicio + (tam - nz));
  }
  out.insert(out.end(), hd.p + z + nz, hd.p + hd.n);
  return out;
}
