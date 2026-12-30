// Sólo el hilo de dibujo publica texturas. Leer los tres recursos en paralelo
// con la entrada al mapa. El banco de chaqueta no corresponde al esqueleto.
struct DatosTrunksAR {
  SkB3 sk;
  Tk menu, vuelo;
};
static const DatosTrunksAR* TrunksAR(int forma) try {
  if (forma < 0 || forma > 1 || dbz3::another_road::trunks20::Traje() < 3) return nullptr;
  struct Carga {
    std::future<DatosTrunksAR> tarea;
    DatosTrunksAR datos;
    bool pedido = false;
    unsigned generacion = 0;
    int reintentos = 0;
  };
  static Carga formas[2];
  auto& c = formas[forma];
  if (!c.pedido) {
    c.pedido = true;
    const auto dir = dbz3::another_road::b3::RutaRecursos() / "trunks20";
    c.tarea = std::async(std::launch::async, [dir, forma] {
      const auto nombre = std::to_string(forma);
      DatosTrunksAR d;
      d.sk = LeerSkCpu(dir / (nombre + ".sk"));
      if (d.sk.suf.size() != 52 || !(d.sk.alto > 0) || d.sk.imgs.empty() || d.sk.malla.tris.empty() ||
          !LeerTk(dir / (nombre + "_menu.tk"), d.menu) || d.menu.nb != 52 ||
          !d.menu.clip[0].cuadros || !d.menu.clip[7].cuadros ||
          !LeerTk(dir / (nombre + "_vuelo.tk"), d.vuelo) || d.vuelo.nb != 52)
        return DatosTrunksAR{};
      for (int k = 0; k < 6; ++k)
        if (!d.vuelo.clip[k].cuadros) return DatosTrunksAR{};
      return d;
    });
  }
  if (c.tarea.valid()) {
    if (c.tarea.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
    c.datos = c.tarea.get();
    if (c.datos.sk.imgs.empty()) {
      dbz3::another_road::trunks20::FalloCarga();
      REXLOG_WARN("dbz3 AR: recursos de Trunks incompletos, forma {}", forma);
      return nullptr;
    }
  }
  auto& sk = c.datos.sk;
  if (sk.imgs.empty() || !dbz3::another_road::GraficosDisponiblesAR()) return nullptr;
  const auto gen = dbz3::another_road::GeneracionAR();
  if (gen != c.generacion) {
    sk.tx.clear();
    c.generacion = gen;
    c.reintentos = 0;
  }
  for (int i = 0; i < 6 && sk.tx.size() < sk.imgs.size(); ++i) {
    auto tex = ps2::Crear(sk.imgs[sk.tx.size()], false);
    if (!tex) {
      if (++c.reintentos >= 60) dbz3::another_road::trunks20::FalloCarga();
      return nullptr;
    }
    c.reintentos = 0;
    sk.tx.push_back(std::move(tex));
    if (sk.tx.size() == sk.imgs.size())
      REXLOG_INFO("dbz3 AR: Trunks con armadura forma {} listo, {} triangulos", forma, sk.malla.tris.size());
  }
  return sk.tx.size() == sk.imgs.size() ? &c.datos : nullptr;
} catch (const std::exception& e) {
  dbz3::another_road::trunks20::FalloCarga();
  REXLOG_WARN("dbz3 AR: carga de Trunks cancelada {}", e.what());
  return nullptr;
}