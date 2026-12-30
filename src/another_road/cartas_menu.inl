// Dibujo y superficies interactivas de la colección. Coordenadas del editor AR.
struct ZonaCartas {
  float x, y, w, h;
  bool contiene(ImVec2 q) const { return q.x >= x && q.x < x + w && q.y >= y && q.y < y + h; }
};

struct PlanoCartas {
  static constexpr int kFilas = 9;
  float izq, der;
  ZonaCartas pestana(int i) const {
    const float w = (der - izq - 21) / 4;
    return {izq + i * (w + 7), 129, w, 53};
  }
  ZonaCartas filtro(int i) const {
    const float w = (419 - izq - 12) / 3;
    return {izq + i * (w + 6), 198, w, 39};
  }
  ZonaCartas fila(int i) const { return {izq + 6, 285 + 43.f * i, 393 - izq, 41}; }
  ZonaCartas lista() const { return {izq, 249, 420 - izq, 446}; }
  ZonaCartas accion(int i) const {
    if (i == 0) return {izq, 718, 144, 64};
    const float w = (420 - izq - 160) / 2;
    return {izq + 152 + (i - 1) * (w + 8), 718, w, 64};
  }
  static constexpr ZonaCartas mesa(int i, bool sel, float cierre = 1.f) {
    const float k = sel ? 1.13f : 1.f;
    const float w = 126.f * k * cierre, h = 192.f * k;
    const float cx = 111.f + 69.f * i, cy = i % 2 ? 492.f : 274.f;
    return {cx - w * .5f, cy - h * .5f, w, h};
  }
  static constexpr ZonaCartas opcion(bool comprar) { return {comprar ? 258.f : 636.f, 553, 306, 72}; }
};

struct TintaCarta { ImU32 claro, base, oscuro, canto; };
constexpr TintaCarta tintaCarta(int categoria) {
  constexpr TintaCarta colores[] = {
      {C(0xe4f58d), C(0x54894b), C(0x15382d), C(0xf0dda0)},
      {C(0xa6ecff), C(0x367aa0), C(0x192f57), C(0xd0e6f4)},
      {C(0xffd285), C(0xb76638), C(0x502537), C(0xffdf9a)},
  };
  return colores[std::clamp(categoria, 0, 2)];
}

void Lienzo::motivoCarta(const DefCarta& c, float x, float y, float radio) const {
  if (!c.dirs_mask) {
    estilo().icono(eb::Carta(int(c.categoria), c.atributo), x, y, radio);
    return;
  }
  static constexpr int dx[] = {0, 1, 1, 1, 0, -1, -1, -1};
  static constexpr int dy[] = {-1, -1, 0, 1, 1, 1, 0, -1};
  const ImU32 color = tintaCarta(int(c.categoria)).claro;
  for (int i = 0; i < 8; ++i) {
    const float u = float(dx[i]), v = float(dy[i]);
    const float nx = x + .76f * radio * u, ny = y + .76f * radio * v;
    const bool activa = (c.dirs_mask & (1 << i)) != 0;
    const float lado = .34f * radio, k = lado * .5f;
    caja(nx - k, ny - k, lado, lado, C(0x101c28), .06f * radio);
    borde(nx - k, ny - k, lado, lado, activa ? color : C(0x627d80), .06f * radio, .04f * radio);
    if (!activa) continue;
    const float xb = nx - .26f * radio * u, yb = ny - .26f * radio * v;
    raya(x + .21f * radio * u, y + .21f * radio * v, xb, yb, C(0x101c28), .19f * radio);
    raya(x + .21f * radio * u, y + .21f * radio * v, xb, yb, color, .10f * radio);
    d->AddTriangleFilled(p(nx, ny), p(xb - v * .14f * radio, yb + u * .14f * radio),
                         p(xb + v * .14f * radio, yb - u * .14f * radio), color);
  }
  const float k = .21f * radio;
  d->AddQuadFilled(p(x, y - k), p(x + k, y), p(x, y + k), p(x - k, y), color);
  d->AddQuadFilled(p(x, y - .53f * k), p(x + .53f * k, y), p(x, y + .53f * k), p(x - .53f * k, y), C(0x1b2b36));
}

void Lienzo::carta(const DefCarta& c, float x, float y) const {
  const int categoria = std::clamp(int(c.categoria), 0, 2);
  const auto [vivo, medio, oscuro, metal] = tintaCarta(categoria);
  constexpr ImU32 negro = C(0x0d1822);
  const float cx = x + 72, cy = y + 97;
  caja(x + 3, y + 5, 144, 220, C(0x030a14, 225), 10);
  caja(x, y, 144, 220, negro, 10);
  caja(x + 2, y + 2, 140, 216, C(0xa2713e), 9);
  caja(x + 4, y + 4, 136, 212, metal, 8);
  caja(x + 7, y + 7, 130, 206, oscuro, 6);
  borde(x + 9, y + 9, 126, 202, metal & C(0xffffff, 151), 5, 1);

  // Ventana impresa. El motivo nítido de cada atributo viene del atlas del proyecto.
  const ImVec2 p0 = p(x + 11, y + 42), p1 = p(x + 133, y + 153);
  d->AddRectFilledMultiColor(p0, p1, medio, oscuro, oscuro, medio);
  d->PushClipRect(p0, p1, true);
  d->AddCircleFilled(p(cx, cy), 42 * a.s, oscuro, 48);
  d->AddCircleFilled(p(cx, cy), 37 * a.s, medio, 48);
  d->AddCircle(p(cx, cy), 42 * a.s, vivo & C(0xffffff, 120), 48, 1.4f * a.s);
  d->AddCircle(p(cx, cy), 47 * a.s, metal & C(0xffffff, 105), 48, a.s);
  for (int i = 0; i < 4; ++i) {
    const float pie = x + 23 + 5.f * i;
    raya(pie - 46, y + 152, pie + 63, y + 42, vivo & C(0xffffff, 100 - 18 * i), 1.5f);
    raya(pie + 39, y + 152, pie + 133, y + 42, metal & C(0xffffff, 88 - 17 * i), 1);
  }
  const auto pose = static_cast<S>(int(S::card_sil_0) + std::clamp(c.atributo, 0, 8));
  if (categoria == 0) {
    if (!sprite(pose, x + 18, y + 44, 108, 108)) motivoCarta(c, cx, cy, 29);
  } else {
    motivoCarta(c, cx, cy, 47);
  }
  d->PopClipRect();
  borde(x + 11, y + 42, 122, 111, metal, 0, 1.5f);
  for (float dx : {13.f, 127.f}) {
    caja(x + dx, y + 44, 4, 4, vivo);
    caja(x + dx, y + 147, 4, 4, vivo);
  }

  d->AddRectFilledMultiColor(p(x + 11, y + 11), p(x + 133, y + 39), medio, medio, oscuro, oscuro);
  raya(x + 12, y + 12, x + 132, y + 12, metal, 1);
  const int atributo = std::clamp(c.atributo, 0, 8);
  const auto titulo = categoria == 0 ? static_cast<cu::Rotulo>(atributo)
      : categoria == 1 ? cu::Enlaces : cu::Diagonales;
  txt(cx, y + 25, 112, 19, cu::Tr(IdiomaCartas(), titulo));

  caja(x + 11, y + 157, 122, 53, negro, 4);
  d->AddQuadFilled(p(x + 66, y + 159), p(x + 132, y + 159), p(x + 132, y + 208), p(x + 49, y + 208), oscuro);
  raya(x + 11, y + 157, x + 133, y + 157, metal, 2);
  raya(x + 66, y + 161, x + 50, y + 207, vivo, 1.3f);
  estilo().icono(eb::Carta(categoria, c.atributo), x + 32, y + 177, 14);
  txt(x + 30, y + 200, 39, 13, c.id);
  txt(x + 95, y + 185, 66, 42, "+" + to_string(c.puntos), true);
}

void Lienzo::dorso(float x, float y, float w, float h, bool vacio, bool sel) const {
  const float cx = x + w * .5f, cy = y + h * .5f;
  const float margen = std::min(w, h) * .057f;
  if (sel) borde(x - 5, y - 5, w + 10, h + 10, oro, 11, 5);
  caja(x + 3, y + 5, w, h, C(0x050a12, 210), 11);
  caja(x, y, w, h, vacio ? C(0x274947) : C(0xe4cc94), 11);
  caja(x + margen, y + margen, w - 2 * margen, h - 2 * margen,
       vacio ? C(0x142d38) : C(0x153b4a), 6);
  const float r = std::min(w, h) * .35f;
  if (vacio) {
    raya(cx - r * .34f, cy, cx + r * .34f, cy, C(0x597c81), 3);
    return;
  }
  const ImVec2 p0 = p(x + margen, y + margen), p1 = p(x + w - margen, y + h - margen);
  DibujarImagenAR(d, "ar_equipo_verde", p0, p1, true, C(0xe7dcb1, 142));
  d->PushClipRect(p0, p1, true);
  for (int i = 0; i < 3; ++i)
    bandaAR(x - w * .2f + i * w * .11f, y + margen, w * .7f, h - 2 * margen, C(0xb9f9e3, 29), w * .50f);
  d->PopClipRect();
  borde(x + margen, y + margen, w - 2 * margen, h - 2 * margen, C(0xe3cb96, 188), 4, 1.4f);
  d->AddQuadFilled(p(cx, cy - r * 1.22f), p(cx + r * 1.22f, cy),
                   p(cx, cy + r * 1.22f), p(cx - r * 1.22f, cy), C(0xd9c38b));
  d->AddQuadFilled(p(cx, cy - r * 1.13f), p(cx + r * 1.13f, cy),
                   p(cx, cy + r * 1.13f), p(cx - r * 1.13f, cy), C(0x12354a));
  punto(cx, cy, r * .78f, C(0x0b2433));
  bola(cx, cy, r * .60f, 4);
}

bool Lienzo::encimaCartas(ZonaCartas z) const {
  const auto& io = ImGui::GetIO();
  if (u.accion != Interfaz::Accion::Ninguna || io.AppFocusLost || !ImGui::IsMousePosValid(&io.MousePos)) return false;
  return z.contiene({(io.MousePos.x - a.p0.x) / a.s, (io.MousePos.y - a.p0.y) / a.s});
}

void Lienzo::panelCartas(ZonaCartas z, ImU32 color) const {
  caja(z.x + 3, z.y + 5, z.w, z.h, C(0x071622, 210), 6);
  caja(z.x, z.y, z.w, z.h, color, 6);
  if (z.h >= 400) {
    // Acabado del marco B3 a escala de panel; los botones conservan sus áreas de clic.
    st::Frame(d, p(z.x + 5, z.y + 5), p(z.x + z.w - 5, z.y + z.h - 5), .43f * a.s, false);
  } else {
    borde(z.x, z.y, z.w, z.h, C(0xa98c58), 6, 2);
    raya(z.x + 12, z.y + 1, z.x + z.w - 12, z.y + 1, C(0xe3c584), 2);
  }
}

void Lienzo::botonCartas(ZonaCartas z, const string& texto, bool sel, bool apagado) const {
  const ImU32 tintaBoton = apagado ? C(0x283941) : C(0x12283b);
  caja(z.x + 2, z.y + 4, z.w, z.h, C(0x071622, 211), 5);
  if (!sprite(sel ? S::shop_tab_norm : S::shop_tab_buy, z.x, z.y, z.w, z.h,
              apagado ? C(0x778588) : sel ? C(0xe2f8f6) : C(0xa8c6c1))) {
    caja(z.x, z.y, z.w, z.h, tintaBoton, 5);
    bandaAR(z.x + 4, z.y + 4, z.w - 8, 13, sel ? C(0x8beada, 148) : C(0x9cadbe, 55), 7);
  }
  if (sel) {
    bandaAR(z.x + 2, z.y + z.h - 7, z.w - 4, 5, oro, 7);
    borde(z.x, z.y, z.w, z.h, oro, 5, 2);
  } else if (encimaCartas(z)) {
    borde(z.x, z.y, z.w, z.h, C(0xbde9ca), 5, 2);
  }
  txt(z.x + z.w * .5f, z.y + z.h * .55f, z.w - 22, std::min(z.h - 11, 29.f), texto, sel, apagado);
}

void Lienzo::parrafoCarta(float x, float y, float w, float h, const string& s) const {
  auto* font = launcher::ui::GetFonts().speech;
  if (!font) font = ImGui::GetFont();
  const float ancho = w * a.s, alto = h * a.s;
  float cuerpo = 28.f * a.s;
  auto dim = font->CalcTextSizeA(cuerpo, 1e6f, ancho, s.c_str());
  while (dim.y > alto && cuerpo > 15.f * a.s) {
    cuerpo *= .92f;
    dim = font->CalcTextSizeA(cuerpo, 1e6f, ancho, s.c_str());
  }
  const ImVec4 limites{p(x, y).x, p(x, y).y, p(x + w, y + h).x, p(x + w, y + h).y};
  d->AddText(font, cuerpo, p(x, y), C(0xe4f0e2), s.c_str(), nullptr, ancho, &limites);
}

void Lienzo::cartas() const {
  const float extra = margenEditor();
  const PlanoCartas g{-178 - extra, 1378 + extra};
  const auto lista = u.Album();
  const bool tienda = u.pestana == 3;
  const int total = int(lista.size());
  const int fila = std::clamp(u.fila, 0, total - 1), inicio = fila / PlanoCartas::kFilas * PlanoCartas::kFilas;
  const auto* c = lista[fila];
  const bool abrir = fila == total - 1;
  const int cerrada = u.partida.PrimeraCerrada(u.Clave());
  const int saldo = u.partida.Zenies(), idioma = IdiomaCartas();
  const auto tr = [&](cu::Rotulo s) { return cu::Tr(idioma, s); };
  const auto estado = c ? EstadoCarta(u, *c) : cu::Estado::Bloqueada;
  const bool comprable = estado == cu::Estado::Disponible;
  const auto im = st::ImagenFondo(ImGui::GetIO());
  if (!fondo("ar_equipo_verde"))
    d->AddRectFilledMultiColor(im.p0, im.p1, C(0x46724c), C(0x16483d), C(0x102b3e), C(0x23584a));
  d->AddRectFilledMultiColor(im.p0, im.p1, C(0x06302a, 18), C(0x092e39, 36), C(0x091c2e, 165), C(0x062b2b, 125));

  const float ancho = g.der - g.izq;
  const float rotuloW = std::min(730.f, ancho * .52f);
  rotulo(g.izq, 22, rotuloW, tr(tienda ? cu::TiendaCartas : cu::MisCartas), tienda ? 2 : 1);
  const float monedero = g.der - 324, persona = g.izq + rotuloW - 8;
  if (tienda) {
    bandaAR(persona, 41, monedero - persona + 13, 61, C(0x082b35, 234), 25);
    nombreAjustado((persona + monedero) * .5f + 6, 71, monedero - persona - 37, 28, 21, Nombre(u, u.Clave()));
  }
  bandaAR(monedero, 41, 324, 61, C(0x09283a), 23);
  bandaAR(monedero + 5, 44, 313, 24, C(0x28646a), 11);
  raya(monedero + 5, 103, g.der - 24, 103, oro, 2.5f);
  txt(monedero + 105, 72, 127, 24, tr(cu::Saldo));
  txt(monedero + 232, 72, 157, 38, to_string(saldo) + " Z", true);

  bandaAR(g.izq - 8, 121, ancho + 17, 69, C(0x062334, 242), 16);
  for (int i = 0; i < 4; ++i) {
    const auto tipo = static_cast<cu::Rotulo>(cu::Atributos + i);
    const auto z = g.pestana(i);
    botonCartas(z, tr(tipo), i == u.pestana);
    const ImU32 acento = i == 3 ? C(0x97e9f4) : tintaCarta(i).claro;
    bandaAR(z.x + 9, z.y + 12, 31, z.h - 24, acento, 16);
  }
  if (tienda) {
    for (int i = 0; i < cu::kFiltros; ++i)
      botonCartas(g.filtro(i), tr(cu::kFiltroTexto[i]), i == u.filtro_tienda);
  } else {
    const auto z = g.lista();
    nombreAjustado(z.x + z.w * .5f, 219, z.w - 24, 28, 20, Nombre(u, u.Clave()));
  }

  const float copiasX = 230, precioX = 342;
  panelCartas(g.lista(), C(0x0b2534, 248));
  bandaAR(g.izq + 6, 253, 408 - g.izq, 30, C(0x1b5156), 13);
  txt((g.izq + 198) * .5f, 268, 188 - g.izq, 22, tr(cu::Carta));
  txt(copiasX, 268, 99, 22, tr(tienda ? cu::Posees : cu::Libres));
  txt(precioX, 268, 116, 22, tr(cu::Precio));
  if (total > PlanoCartas::kFilas) {
    const float alto = 387.f * PlanoCartas::kFilas / total;
    caja(405, 285, 6, 387, C(0x071924), 3);
    caja(405, 285 + float(inicio) / ((total - 1) / PlanoCartas::kFilas * PlanoCartas::kFilas) * (387 - alto),
         6, alto, oro, 3);
  }
  for (int i = inicio; i < std::min(total, inicio + PlanoCartas::kFilas); ++i) {
    const auto z = g.fila(i - inicio);
    const auto* def = lista[i];
    const bool sel = i == fila;
    const float cy = z.y + z.h * .5f, nombreX = (g.izq + 58 + 172) * .5f;
    const ImU32 franja = sel ? C(0x087e8c) : i % 2 ? C(0x0d303c) : C(0x17424a);
    bandaAR(z.x + 2, z.y, z.w - 2, z.h, franja, 13);
    if (sel) {
      bandaAR(z.x + 6, z.y + 2, z.w - 10, 14, C(0xa9f2d5, 66), 7);
      raya(z.x + 4, z.y + z.h - 2, z.x + z.w - 14, z.y + z.h - 2, oro, 2);
    } else if (encimaCartas(z)) {
      raya(z.x + 4, z.y + z.h - 2, z.x + z.w - 14, z.y + z.h - 2, C(0xb3ded0), 2);
    }
    if (!def) {
      const bool ranura = i == total - 1;
      txt(z.x + z.w * .5f, cy, z.w - 25, 26, tr(!ranura ? cu::Quitar : cerrada < 0 ? cu::TodasAbiertas : cu::Abrir),
          sel, ranura && cerrada < 0);
      continue;
    }
    bandaAR(z.x + 4, z.y + 6, 14, z.h - 12, tintaCarta(int(def->categoria)).claro, 7);
    motivoCarta(*def, z.x + 29, cy, 15);
    const bool nueva = EsCartaNueva(u, *def);
    nombreAjustado(nombreX, cy, 114 - g.izq, 25, 18, cu::NombreCarta(idioma, *def), sel);
    if (nueva) punto(174, cy, 4, oro);
    const int copias = tienda ? u.partida.CopiasTotales(def->id) : u.partida.CopiasDisponibles(def->id);
    txt(copiasX, cy, 94, 24, tienda ? to_string(copias) + " / 30" : to_string(copias), false, !copias);
    const auto situacion = EstadoCarta(u, *def);
    const bool precio = situacion == cu::Estado::Disponible || situacion == cu::Estado::SinSaldo;
    txt(precioX, cy, 111, 23, precio ? to_string(def->precio_tienda) + " Z" : tr(cu::EstadoTexto(situacion)),
        sel && situacion == cu::Estado::Disponible, !precio || situacion == cu::Estado::SinSaldo);
  }
  if (tienda && total == 1) txt((g.izq + 420) * .5f, 475, 384 - g.izq, 30, tr(cu::Nada));
  if (c) txt((g.izq + 420) * .5f, 676, 320, 21,
             to_string(fila + (tienda ? 1 : 0)) + " / " + to_string(total - (tienda ? 1 : 2)));

  panelCartas({437, 198, 314, 584}, C(0x0a2638, 247));
  d->AddRectFilledMultiColor(p(452, 214), p(736, 645), C(0x1a4a4b), C(0x255354), C(0x071527), C(0x071527));
  DibujarImagenAR(d, "ar_equipo_verde", p(452, 214), p(736, 645), true, C(0xafdfc1, 64));
  borde(452, 214, 284, 431, C(0x8cb79f, 159), 5, 1.5f);
  if (c) {
    auto ampliada = *this;
    ampliada.a.p0 = p(471.6f, 239);
    ampliada.a.s *= 1.7f;
    ampliada.carta(*c, 0, 0);
    txt(594, 628, 246, 21, string(tr(cu::Nivel)) + "  " + to_string(c->nivel));
    bandaAR(451, 652, 286, 41, C(0x16505a), 19);
    const string estadoCarta = comprable ? to_string(c->precio_tienda) + " Z" : tr(cu::EstadoTexto(estado));
    txt(594, 671, 274, 30, estadoCarta, comprable);
    const int poseidas = u.partida.CopiasTotales(c->id), libres = u.partida.CopiasDisponibles(c->id);
    txt(594, 709, 280, 23, string(tr(cu::Posees)) + "  " + to_string(poseidas) + " / 30");
    txt(594, 743, 280, 23, EsCartaNueva(u, *c) ? tr(cu::Nuevo) : string(tr(cu::Libres)) + "  " + to_string(libres),
        EsCartaNueva(u, *c));
  } else {
    if (abrir) candado(594, 411, 68, cerrada >= 0 && saldo >= kPrecioRanura);
    else estilo().icono(eb::Sello::Abierto, 594, 411, 64);
    txt(594, 671, 280, 28, tr(!abrir ? cu::Quitar : cerrada < 0 ? cu::TodasAbiertas : cu::Abrir), true);
    if (!abrir || cerrada >= 0)
      txt(594, 723, 280, 26, abrir ? to_string(kPrecioRanura) + " Z" : string(tr(cu::Ranura)) + " " + to_string(u.slot + 1));
  }

  const float detalleW = g.der - 768, cx = 768 + detalleW * .5f;
  panelCartas({768, 198, detalleW, 584}, C(0x0b2637, 246));
  bandaAR(784, 219, detalleW - 32, 46, C(0x1b5156), 19);
  const auto* tb = u.partida.TableroDe(u.Clave());
  const auto* puesta = tb ? u.cat.BuscarCarta(tb->casillas[u.slot]) : nullptr;
  const auto nombre = c ? cu::NombreCarta(idioma, *c) : string(tr(abrir ? cu::Abrir : cu::Quitar));
  nombreAjustado(cx, 241, detalleW - 56, 38, 27, nombre, true);
  if (c) parrafoCarta(796, 282, detalleW - 56, 92, cu::DescCarta(idioma, *c));
  raya(786, 382, g.der - 18, 382, C(0xb5ab78), 2);
  bandaAR(784, 388, detalleW - 32, 34, C(0x1b5156), 16);
  txt(cx, 406, detalleW - 36, 25, tr(cu::Comparar));
  estadisticas(784, 440, detalleW - 32, c);
  raya(786, 735, g.der - 18, 735, C(0xb5ab78), 2);
  const string ranura = string(tr(cu::Ranura)) + " " + to_string(u.slot + 1) + "  /  " +
      (puesta ? cu::NombreCarta(idioma, *puesta) : tr(cu::Vacia));
  nombreAjustado(cx, 758, detalleW - 39, 25, 18, ranura);

  const auto principal = abrir ? cu::Abrir : !c ? cu::Quitar : tienda ? cu::Comprar : cu::Equipar;
  const bool equipo = c && (!tienda && (u.partida.CopiasDisponibles(c->id) > 0 || puesta == c));
  const bool activo = abrir ? cerrada >= 0 && saldo >= kPrecioRanura : !c || (tienda ? comprable : equipo);
  botonCartas(g.accion(0), tr(cu::Volver), false);
  botonCartas(g.accion(1), tr(principal), activo, !activo);
  if (c && !tienda) botonCartas(g.accion(2), tr(cu::Comprar), false, !comprable);
  std::vector<std::pair<const char*, const char*>> mandos = {
      {"PAD", tr(cu::Seleccionar)}, {"LB", ""}, {"RB", tr(cu::Pestana)}, {"B", tr(cu::Volver)}, {"A", tr(principal)}};
  if (tienda) mandos.emplace_back("Y", tr(cu::Filtro));
  else if (c) mandos.emplace_back("X", tr(cu::Comprar));
  ayuda(mandos);
}

void Lienzo::confirmarCompra() const {
  const int idioma = IdiomaCartas();
  const auto tr = [&](cu::Rotulo s) { return cu::Tr(idioma, s); };
  const auto* c = u.accion == Interfaz::Accion::Comprar ? u.compra_pendiente : nullptr;
  const int precio = c ? c->precio_tienda : kPrecioRanura;
  const string nombre = c ? cu::NombreCarta(idioma, *c)
      : Nombre(u, u.Clave()) + "  /  " + tr(cu::Ranura) + " " + to_string(u.ranura_pendiente + 1);
  velo();
  panelCartas({222, 241, 756, 418}, C(0x112f40));
  bandaAR(238, 257, 724, 62, C(0x166775), 25);
  bandaAR(247, 259, 707, 22, C(0xa2e9cc, 113), 12);
  raya(244, 317, 939, 317, oro, 3);
  txt(600, 287, 644, 41, tr(c ? cu::Comprar : cu::Abrir), true);
  dosLineas(600, 359, 678, 38, nombre);
  raya(252, 406, 948, 406, C(0xb5ab78), 2);
  txt(419, 446, 300, 27, tr(cu::Precio));
  txt(781, 446, 300, 27, tr(cu::SaldoFinal));
  txt(419, 496, 300, 39, to_string(precio) + " Z", true);
  txt(781, 496, 300, 39, to_string(u.partida.Zenies() - precio) + " Z");
  botonCartas(PlanoCartas::opcion(false), tr(cu::Cancelar), !u.aceptar);
  botonCartas(PlanoCartas::opcion(true), tr(cu::Confirmar), u.aceptar);
}

void Lienzo::ratonCartas(const ImGuiIO& io) const {
  if (u.smoke || io.AppFocusLost || u.edad < .16f || !ImGui::IsMousePosValid(&io.MousePos)) return;
  const ImVec2 q{(io.MousePos.x - a.p0.x) / a.s, (io.MousePos.y - a.p0.y) / a.s};
  const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  if (u.accion != Interfaz::Accion::Ninguna) {
    if (!click || (u.accion != Interfaz::Accion::Comprar && u.accion != Interfaz::Accion::Abrir)) return;
    if (PlanoCartas::opcion(false).contiene(q)) u.ResolverConfirmacion({B});
    if (PlanoCartas::opcion(true).contiene(q)) {
      u.aceptar = true;
      u.ResolverConfirmacion({A});
    }
    return;
  }
  if (u.pantalla == P::ElegirCarta) {
    if (!click || u.salida_carta >= 0) return;
    if (u.elegida_en >= 0) {
      constexpr ZonaCartas cartaRevelada{784, 152, 392, 638};
      if (cartaRevelada.contiene(q)) u.ProcesarMenu({A});
      return;
    }
    const int n = std::min(int(u.partida.OfertaCarta().size()), 9);
    if (u.fila >= 0 && u.fila < n && PlanoCartas::mesa(u.fila, true).contiene(q)) return u.ProcesarMenu({A});
    for (int i = 0; i < n; ++i) {
      if (!PlanoCartas::mesa(i, false).contiene(q)) continue;
      u.fila = i;
      b3::SonidoMenu(2);
      return;
    }
    return;
  }
  if (u.pantalla != P::Cartas || (!click && !io.MouseWheel)) return;
  const float extra = margenEditor();
  const PlanoCartas g{-178 - extra, 1378 + extra};
  const auto lista = u.Album();
  if (g.lista().contiene(q) && io.MouseWheel && !click) {
    u.fila = std::clamp(u.fila + (io.MouseWheel > 0 ? -1 : 1), 0, int(lista.size()) - 1);
    return;
  }
  if (!click) return;
  for (int i = 0; i < 4; ++i) {
    if (!g.pestana(i).contiene(q) || i == u.pestana) continue;
    b3::SonidoMenu(2);
    return CambiarPestanaCartas(u, i);
  }
  if (u.pestana == 3) {
    for (int i = 0; i < cu::kFiltros; ++i)
      if (g.filtro(i).contiene(q)) return CambiarFiltroCartas(u, i);
  }
  const int seleccion = std::clamp(u.fila, 0, int(lista.size()) - 1);
  const int inicio = seleccion / PlanoCartas::kFilas * PlanoCartas::kFilas;
  for (int i = inicio; i < std::min(int(lista.size()), inicio + PlanoCartas::kFilas); ++i) {
    if (!g.fila(i - inicio).contiene(q)) continue;
    if (u.fila != i) b3::SonidoMenu(2);
    u.fila = i;
    return;
  }
  if (g.accion(0).contiene(q)) return u.ProcesarMenu({B});
  if (g.accion(1).contiene(q)) return u.ProcesarMenu({A});
  if (u.pestana != 3 && lista[seleccion] && g.accion(2).contiene(q)) u.ProcesarMenu({X});
}
