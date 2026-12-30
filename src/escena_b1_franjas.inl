// Dentro de raster::Superficie (solo el reproductor de B1). Al partir por Y
// cada fila arranca en el mismo x0: no se reagrupan las sumas de los bordes.
static constexpr int Filas = 16;
struct Encargo {
  const Tri* tri;
  int pase;
};
struct Franja {
  int y;
  std::vector<Encargo> lista;
};
std::array<Franja, (H + Filas - 1) / Filas> franjas{};

// Comprobacion a resolucion interna, sin capturar ni exportar contenido.
// En pruebas calcula tambien la referencia desde el mismo color de fondo.
void CotejarFranjas(const ps2::Escena::Entorno& e) {
  auto color = rgba;
  auto z = profundidad;
  auto mascara = cubierto;
  PintarSerie(e);
  color.swap(rgba);
  z.swap(profundidad);
  mascara.swap(cubierto);
  PintarFranjas(e);
  size_t dc=0, dz=0, dm=0;
  for (size_t i=0; i<rgba.size(); ++i) {
    dc += color[i] != rgba[i];
    dz += std::bit_cast<uint32_t>(z[i]) != std::bit_cast<uint32_t>(profundidad[i]);
    dm += mascara[i] != cubierto[i];
  }
  REXLOG_INFO("B1exacto n={} rgba={} z={} mascara={}", rgba.size(),dc,dz,dm);
}

void PintarFranjas(const ps2::Escena::Entorno& e) {
  for (size_t j=0; j<franjas.size(); ++j) {
    franjas[j].y = int(j) * Filas;
    franjas[j].lista.clear();
  }
  // La lista ya esta ordenada, incluida la cola ZMSK. La transicion del
  // cielo es global: hay que borrar Z incluso donde no caiga ningun actor.
  const bool separar = !orden.empty() && orden.front().pase == 0 && orden.back().pase != 0;
  for (const auto& p : orden) {
    for (size_t i=p.primero; i<p.fin; ++i) {
      const auto& tr = tris[i];
      const float a=tr.v[0].y, b=tr.v[1].y, c=tr.v[2].y;
      const int y0=std::max(0, int(std::floor(std::min({a,b,c}))));
      const int y1=std::min(H, int(std::ceil(std::max({a,b,c}))));
      if (y0 >= y1) continue;
      for (int j=y0/Filas; j<=(y1-1)/Filas; ++j) franjas[j].lista.push_back({&tr,p.pase});
    }
  }
  const bool gs = NieblaGsB1();
#if defined(_M_X64) || defined(__x86_64__)
  const auto mxcsr = _mm_getcsr();
#endif
  // La llamada es sincrona: ningun hilo conserva referencias al salir.
  std::for_each(std::execution::par, franjas.begin(), franjas.end(), [&](const Franja& f) {
#if defined(_M_X64) || defined(__x86_64__)
    const auto previo = _mm_getcsr();
    _mm_setcsr(mxcsr);
#endif
    const int fin = std::min(H, f.y + Filas);
    auto limpiar = [&] {
      std::fill(profundidad.begin()+f.y*W, profundidad.begin()+fin*W, 0.f);
    };
    bool pendiente = separar;
    for (const auto& t : f.lista) {
      if (pendiente && t.pase != 0) { limpiar(); pendiente = false; }
      Dibujar<true>(*t.tri, t.pase, e, f.y, fin, gs);
    }
    if (pendiente) limpiar();
#if defined(_M_X64) || defined(__x86_64__)
    _mm_setcsr(previo);
#endif
  });
}
