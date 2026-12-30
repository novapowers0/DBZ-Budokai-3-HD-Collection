// SPDX-License-Identifier: MIT
// Incluido dentro del espacio privado de mapa_render.cpp.
namespace namek {
unsigned mezcla(unsigned x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  return x ^ (x >> 16);
}
float ruido(unsigned n) { return float(mezcla(n) >> 8) * (1.f / 16777216.f); }
P entre(P p, P q, float t) { return {p.x + t * (q.x - p.x), p.y + t * (q.y - p.y)}; }
C tono(C a, C b, float t) {
  const int k = int(std::clamp(t, 0.f, 1.f) * 256);
  auto canal = [&](int s) { return (((a >> s) & 255) * (256 - k) + ((b >> s) & 255) * k) >> 8; };
  return canal(0) | canal(8) << 8 | canal(16) << 16 | canal(24) << 24;
}

// Plantas en coordenadas locales, recorridas en sentido horario en pantalla.
// El origen ve todas las aristas, incluidas las entrantes de cada ensenada.
constexpr P costa[][16] = {
    {{1.08f, .04f}, {.99f, .25f}, {.47f, .26f}, {.33f, .57f}, {-.02f, .61f}, {-.28f, .36f},
     {-.69f, .52f}, {-.98f, .29f}, {-1.04f, -.06f}, {-.76f, -.13f}, {-.55f, -.42f}, {-.23f, -.38f},
     {.04f, -.71f}, {.38f, -.66f}, {.56f, -.34f}, {1.02f, -.24f}},
    {{.96f, .03f}, {.81f, .34f}, {.78f, .56f}, {.29f, .64f}, {.08f, .31f}, {-.22f, .42f},
     {-.49f, .72f}, {-.79f, .6f}, {-.9f, -.06f}, {-.59f, -.2f}, {-.62f, -.51f}, {-.23f, -.75f},
     {.05f, -.73f}, {.28f, -.5f}, {.81f, -.57f}, {.95f, -.32f}},
    {{1.09f, 0}, {.93f, .18f}, {.49f, .22f}, {.23f, .38f}, {.03f, .41f}, {-.2f, .63f},
     {-.6f, .64f}, {-.78f, .23f}, {-1.07f, .04f}, {-.9f, -.26f}, {-.5f, -.36f}, {-.15f, -.19f},
     {-.02f, -.35f}, {.46f, -.44f}, {.64f, -.38f}, {.72f, -.12f}},
    {{1.08f, .02f}, {.94f, .43f}, {.57f, .53f}, {.27f, .91f}, {-.12f, .85f}, {-.35f, .61f},
     {-.71f, .68f}, {-.97f, .34f}, {-.84f, -.03f}, {-1.02f, -.39f}, {-.51f, -.63f}, {-.29f, -.88f},
     {.11f, -.76f}, {.35f, -.65f}, {.76f, -.68f}, {.78f, -.3f}}};

struct Malla {
  const Canvas& g;
  // Coordenadas homogéneas. Una punta que cruza el plano cercano no debe
  // hacer desaparecer toda la meseta, tampoco con la cámara encima.
  struct Vert { float x, y, z; C color; };
  Vert vert(P p, float h, C color) const {
    const auto& c = g.cam;
    const float z = c.distance * c.cp + c.forward(p.x, p.y), down = c.height - h;
    return {c.focal * ((p.x - c.x) * c.cs + (p.y - c.y) * c.sn), c.focal * (down * c.cp - z * c.sp),
            c.cp * z + c.sp * down, color};
  }
  static P pantalla(Vert v) { return {600 + v.x / v.z, Camera::centroY + v.y / v.z}; }
  void pintar(Vert a, Vert b, Vert c) const {
    const P p = pantalla(a), q = pantalla(b), r = pantalla(c);
    if (std::min({p.y, q.y, r.y}) > 901 || std::max({p.x, q.x, r.x}) < g.left ||
        std::min({p.x, q.x, r.x}) > g.right) return;
    // Relleno sin AA, igual que el resto de la capa. Compartir exactamente
    // los extremos de arista evita filetes entre triángulos.
    auto* d = g.d;
    const P uv = ImGui::GetFontTexUvWhitePixel();
    d->PrimReserve(3, 3);
    d->PrimVtx(g.px(p), uv, a.color);
    d->PrimVtx(g.px(q), uv, b.color);
    d->PrimVtx(g.px(r), uv, c.color);
  }
  void cara(Vert a, Vert b, Vert c) const {
    constexpr float cerca = 24;
    if (std::min({a.z, b.z, c.z}) >= cerca) return pintar(a, b, c);
    Vert pol[4], in[] = {a, b, c};
    int n = 0;
    for (int i = 0; i < 3; ++i) {
      auto u = in[i], w = in[(i + 1) % 3];
      if (u.z >= cerca) pol[n++] = u;
      if ((u.z >= cerca) == (w.z >= cerca)) continue;
      const float k = (cerca - u.z) / (w.z - u.z);
      pol[n++] = {u.x + (w.x - u.x) * k, u.y + (w.y - u.y) * k, cerca, tono(u.color, w.color, k)};
    }
    for (int i = 2; i < n; ++i) pintar(pol[0], pol[i - 1], pol[i]);
  }
  void banda(Vert a, Vert b, Vert c, Vert d) const {
    cara(a, b, c);
    cara(a, c, d);
  }

  void mesa(P centro, float r, float giro, int forma, float base, float h, unsigned sem, float pix) const {
    const float cs = std::cos(giro), sn = std::sin(giro);
    const bool cerca = pix > 135, medio = pix > 60;
    const int pasos = cerca ? 4 : medio ? 2 : 1, n = 16 * pasos;
    const auto& planta = costa[forma];
    struct Corte {
      P borde, pie;
      Vert orilla, agua, cima, interior;
      P dentro;
      float cota;
    };
    Corte perfil[64];
    const float calor = g.v.mapa_fisico == 5 ? .22f : g.v.mapa_fisico == 6 ? -.16f : 0;
    auto pasto = [&](P p) {
      float mancha = std::sin(.041f * p.x + .019f * p.y) + .58f * std::sin(.067f * p.y - .024f * p.x);
      float luz = .46f + .14f * std::sin(.043f * p.y + .008f * p.x) + .08f * mancha;
      const C azul = tono(rgb(0x146578), rgb(0x53beba), luz);
      return tono(azul, rgb(0xdfb865), 1.48f * (mancha + calor - .76f));
    };
    for (int i = 0; i < n; ++i) {
      const int j = i / pasos;
      const unsigned clave = sem + 4 * j + (i % pasos) * (4 / pasos);
      const float f = float(i % pasos) / pasos;
      P p = entre(planta[j], planta[(j + 1) % 16], f);
      if (f == 0) p = entre(p, entre(planta[(j + 15) % 16], planta[(j + 1) % 16], .5f), .19f);
      const float radio = r * (.966f + .061f * ruido(clave));
      P v{(p.x * cs - p.y * sn) * radio, (p.x * sn + p.y * cs) * radio};
      auto punto = [&](float k) { return offset(centro, k * v.x, k * v.y); };
      auto& a = perfil[i];
      a.borde = punto(1);
      a.pie = punto(1.017f + .032f * ruido(clave + 133));
      a.cota = h - std::min(h - base, 20.f) * (.02f + .10f * ruido(clave + 121));
      if (medio) {
        const float onda = .015f * std::sin(g.v.reloj_anim * 1.8f + i * tau * 3 / n + sem % 17);
        if (base == 0) {
          a.agua = vert(a.pie, base, rgb(0xa6ffe1, 202));
          a.orilla = vert(punto(1.108f + onda + .022f * ruido(clave)), base, rgb(0x54f2d2, 0));
        } else {
          a.agua = vert(a.pie, base, rgb(0x132745, 172));
          a.orilla = vert(punto(1.14f), base, rgb(0x164666, 0));
        }
      }
      a.cima = vert(a.borde, a.cota, tono(pasto(a.borde), rgb(0xc8d98b), .21f));
      if (medio) {
        a.dentro = punto(.58f + .09f * ruido(clave + 125));
        a.interior = vert(a.dentro, h, pasto(a.dentro));
      }
    }
    if (medio) {
      for (int i = 0; i < n; ++i) {
        auto &a = perfil[i], &b = perfil[(i + 1) % n];
        banda(a.agua, b.agua, b.orilla, a.orilla);
        if (base == 0 && cerca && ruido(sem + i) > .53f) {
          P p = entre(a.pie, a.borde, -.58f), q = entre(b.pie, b.borde, -.65f);
          cara(vert(p, 0, rgb(0xdcfff1, 192)), vert(q, 0, rgb(0xc1ffed, 108)), a.agua);
        }
      }
    }
    // La luz viene del noroeste en el mundo. Cada bloque conserva su cara
    // iluminada durante un giro y su sombra violeta a ras de agua.
    const auto& c = g.cam;
    P ojo{c.x - c.sn * c.distance * c.cp, c.y + c.cs * c.distance * c.cp};
    for (int i = 0; i < n; ++i) {
      auto &a = perfil[i], &b = perfil[(i + 1) % n];
      const float dx = b.borde.x - a.borde.x, dy = b.borde.y - a.borde.y;
      const float largo = std::max(.01f, std::sqrt(dx * dx + dy * dy));
      const float frente = dy * (ojo.x - a.borde.x) - dx * (ojo.y - a.borde.y);
      if (frente < -largo * r * .42f) continue;
      const float caraSol = (.52f * dx - .85f * dy) / largo;
      const unsigned k = sem + i * (4 / pasos);
      const float luz = .51f + .37f * caraSol + .47f * (ruido(k + 44) - .5f);
      const C roca = tono(rgb(0x814454), rgb(0xffda83), luz);
      const C fondo = tono(rgb(0x432d4b), rgb(0xba6552), luz);
      auto pared = [&](const Corte& e, float f, C col) {
        return vert(entre(e.pie, e.borde, f), base + f * (e.cota - base), col);
      };
      const Vert a0 = pared(a, 0, fondo), b0 = pared(b, 0, fondo);
      const Vert a1 = pared(a, 1, roca), b1 = pared(b, 1, tono(roca, rgb(0xffec94), .13f));
      banda(a0, b0, b1, a1);
      if (!medio || frente <= 0) continue;
      const float t = .16f + .47f * ruido(k + 911);
      const auto surco = vert(entre(a.pie, b.pie, t), base, tono(fondo, rgb(0x321f40), .63f));
      cara(a0, surco, pared(a, .44f + .56f * ruido(k + 600), tono(roca, fondo, .45f)));
      const float filo = .84f + .14f * ruido(k + 62);
      cara(pared(a, filo, roca), b1, pared(a, 1, tono(roca, rgb(0xfff0a3), .66f)));
      if (cerca) {
        const C sombra = tono(fondo, rgb(0x372039), .47f);
        const float q = .32f + .44f * ruido(k + 13);
        const auto m = pared(b, q, sombra);
        cara(b1, m, vert(entre(a.borde, b.borde, .78f), b.cota, fondo));
        if ((k & 3) == 1) cara(m, b0, pared(a, .12f, tono(roca, fondo, .36f)));
        // Las fracturas se quiebran a distintas alturas en lugar de formar
        // otra franja continua que se pueda confundir con un aro de rescate.
        if (largo > 4 && ruido(k + 48) > .26f) {
          auto veta = [&](float u, float v, C color) {
            const P l = entre(a.pie, a.borde, v), d = entre(b.pie, b.borde, v);
            return vert(entre(l, d, u), base + v * (a.cota + u * (b.cota - a.cota) - base), color);
          };
          const float u = .18f + .41f * ruido(k + 71);
          const C filoSol = tono(roca, rgb(0xffedac), .41f);
          const auto punta = veta(u, q, sombra);
          cara(punta, veta(u + .13f, q + .07f, fondo), veta(u + .16f, .94f, roca));
          cara(punta, veta(u + .13f, q + .07f, fondo), veta(u + .19f, q - .23f, fondo));
          cara(veta(u - .06f, q - .05f, filoSol), veta(u + .17f, q - .23f, roca), veta(u, q - .02f, filoSol));
        }
      }
    }
    const auto centroPasto = vert(centro, h, pasto(centro));
    for (int i = 0; i < n; ++i) {
      const auto &a = perfil[i], &b = perfil[(i + 1) % n];
      if (medio) {
        banda(a.cima, b.cima, b.interior, a.interior);
        cara(centroPasto, a.interior, b.interior);
      } else {
        cara(centroPasto, a.cima, b.cima);
      }
    }
    // Una sola tanda de detalle por cubierta. Las UV giran con la costa.
    // El color de fondo también funciona durante la carga de las texturas.
    if (!medio || !g.cap) return;
    auto* dl = g.d;
    dl->PushTexture(g.cap);
    dl->PrimReserve(9 * n, 2 * n + 1);
    const unsigned idx = dl->_VtxCurrentIdx;
    auto capa = [&](P p, Vert v, C tinte) {
      float u = (p.x - centro.x) * (.41f / r), w = (p.y - centro.y) * (.41f / r);
      // A 24 unidades la cubierta ya queda completamente por debajo del encuadre.
      v.z = std::max(v.z, 24.f);
      dl->PrimWriteVtx(g.px(pantalla(v)), {.5f + cs * u + sn * w, .5f + cs * w - sn * u}, tinte);
    };
    capa(centro, centroPasto, rgb(0xbdedff, 147));
    for (int i = 0; i < n; ++i) {
      const auto& a = perfil[i];
      capa(a.dentro, a.interior, rgb(0xc9f0ff, 155));
      capa(a.borde, a.cima, rgb(0xffefb5, 135));
      const unsigned j = idx + 1 + 2 * i, k = idx + 1 + 2 * ((i + 1) % n);
      for (unsigned v : {idx, j, k, j, j + 1, k + 1, k + 1, k, j}) dl->PrimWriteIdx(ImDrawIdx(v));
    }
    dl->PopTexture();
  }

  void arbol(P pie, float suelo, float alto, unsigned sem) const {
    const auto& c = g.cam;
    const P p = offset(pie, alto * (.11f * ruido(sem) - .055f), .04f * alto);
    auto raiz = c.project(pie.x, pie.y, suelo), cima = c.project(p.x, p.y, suelo + alto);
    if (!raiz || !cima || !g.onScreen(cima, 200)) return;
    const float r = alto * cima.k * .243f;
    if (r < 1.4f) return;
    const C sombra = rgb(0x073a52, 124);
    P fin = offset(pie, alto * .31f, alto * .18f);
    auto mancha = vert(fin, suelo, sombra);
    for (int i = 0; i < 8; ++i) {
      auto extremo = [&](int j) { return vert(radial(fin, j * tau / 8, .36f * alto, .64f), suelo, sombra); };
      cara(mancha, extremo(i), extremo(i + 1));
    }
    const float w = std::max(.94f, r * .145f);
    auto tronco = [&](float k, C color) {
      g.tri(offset(raiz.p, -w * k, 0), offset(raiz.p, w * k, 0), offset(cima.p, w * .5f * k, 0), color);
      g.tri(offset(raiz.p, -w * k, 0), offset(cima.p, w * .5f * k, 0), offset(cima.p, -w * .5f * k, 0), color);
    };
    tronco(1.34f, rgb(0x362341));
    tronco(.68f, rgb(0xe4ac70));
    // Las copas se leen como masas lobuladas, con brotes laterales. El
    // anclaje y la sombra sí giran en tres dimensiones alrededor del tronco.
    const C tinta = rgb(0x0a2948), umbra = rgb(0x113e65), hoja = rgb(0x127e92);
    auto copa = [&](P q, float rad) {
      g.dot(q, rad, tinta);
      g.dot(offset(q, 0, -.05f * rad), rad * .90f, umbra);
      g.dot(offset(q, -.13f * rad, -.25f * rad), rad * .69f, hoja);
      if (rad > 4) {
        g.dot(offset(q, -.30f * rad, -.47f * rad), rad * .39f, rgb(0x2cc4bb));
        g.dot(offset(q, -.49f * rad, -.54f * rad), rad * .14f, rgb(0xaff4c7));
      }
    };
    if (r > 5) {
      copa(offset(cima.p, .52f * r, .34f * r), r * .63f);
      copa(offset(cima.p, -.54f * r, .27f * r), r * .55f);
    }
    copa(offset(cima.p, 0, -.24f * r), r * .88f);
  }
};

// En los extremos de una vista ancha dos centros pueden tener igual avance
// pero estar a distancias muy distintas del ojo. Ordenar sobre el plano.
float distancia2(const Camera& c, P p) {
  const float x = p.x - c.x + c.sn * c.distance * c.cp;
  const float y = p.y - c.y - c.cs * c.distance * c.cp;
  return x * x + y * y;
}

void isla(const Canvas& g, P at, float r, float h, unsigned sem, bool poblado) {
  const float giro = tau * ruido(sem + 5), cs = std::cos(giro), sn = std::sin(giro);
  const float z = g.cam.distance + g.cam.forward(at.x, at.y);
  const float pix = r * g.cam.focal / std::max(40.f, z);
  const int forma = poblado ? 3 : int(mezcla(sem + 331) % 3);
  Malla m{g};
  if (poblado) {
    m.mesa(at, r, giro, forma, 0, h, sem, pix);
    return;  // Reservar el llano de las casas y el radio de rescate.
  }
  auto local = [&](float x, float y) { return offset(at, r * (x * cs - y * sn), r * (y * cs + x * sn)); };
  const float relieve = ruido(sem + 220);
  const bool alto = relieve > (r > 115 ? .28f : .52f) && r > 73;
  const P risco = forma == 2 ? local(-.44f, .14f) : local(-.28f, .07f);
  const float ancho = forma == 2 ? .32f : forma == 1 ? .47f : .38f;
  auto terraza = [&] {
    if (!alto) return;
    const float cota = std::min(64.f, h + 11 + ruido(sem + 779) * 21);
    m.mesa(risco, r * ancho, giro + .12f, 2, h, cota, sem + 421, pix * ancho);
    if (r > 98 && forma != 2 && (relieve > .84f || ruido(sem + 129) > .58f))
      m.mesa(local(-.34f, .09f), r * .13f, giro, 0, cota, cota + 12, sem + 823, pix * .13f);
  };
  const P raiz = local(.36f, -.06f);
  const bool fondo = distancia2(g.cam, risco) > distancia2(g.cam, raiz);
  // Agujas aisladas donde se ha deshecho el borde de la terraza.
  // El canal de agua entre el escollo y la costa sigue abierto.
  const P aguja = local(.04f, .89f);
  const bool pinaculos = relieve > .76f && r > 93 && forma != 2;
  const bool detras = distancia2(g.cam, aguja) > distancia2(g.cam, at);
  auto escollos = [&] {
    m.mesa(aguja, r * .143f, giro - .3f, 3, 0, h * .69f, sem + 832, pix * .143f);
    m.mesa(local(.28f, .98f), r * .079f, giro + .5f, 1, 0, h * .42f, sem + 734, pix * .079f);
  };
  if (pinaculos && detras) escollos();
  m.mesa(at, r, giro, forma, 0, h, sem, pix);
  if (fondo) terraza();
  if (pix > 37 && r > 62 && ruido(sem + 71) > .31f) {
    P grupo[] = {raiz, local(.52f, .06f), local(.25f, .09f)};
    const int n = 1 + int(mezcla(sem + 14) % 3);
    int orden[] = {0, 1, 2};
    std::sort(orden, orden + n, [&](int a, int b) {
      return distancia2(g.cam, grupo[a]) > distancia2(g.cam, grupo[b]);
    });
    for (int i = 0; i < n; ++i) {
      int j = orden[i];
      m.arbol(grupo[j], h, (31.f + 10 * ruido(sem + j + 314)) * (1 - .18f * j), sem + j);
    }
  }
  if (!fondo) terraza();
  if (pinaculos && !detras) escollos();
}

size_t paisaje(const Canvas& g, size_t first) {
  struct Isla {
    P p;
    float distancia, radio, alto;
    unsigned sem;
    const CiudadVista* ciudad;
  };
  std::vector<Isla> islas;
  islas.reserve(96);
  const auto& cam = g.cam;
  constexpr float paso = 315;
  const int x0 = int(std::floor(cam.x / paso)), y0 = int(std::floor(cam.y / paso));
  // Desfasar filas, alternar vacíos y grupos, y reservar los pasos entre
  // poblados. Sólo las coordenadas del mundo deciden la forma de cada costa.
  for (int y = y0 - 11; y <= y0 + 11; ++y) {
    for (int x = x0 - 11; x <= x0 + 11; ++x) {
      const unsigned sem = mezcla(unsigned(x) * 73856093u ^ unsigned(y) * 19349663u);
      if (sem % 6 == 0 && ruido(sem + 220) < .85f) continue;
      P p{(x + .24f + .50f * (y & 1)) * paso + 88 * (ruido(sem + 1) - .5f),
          (y + .5f) * paso + 98 * (ruido(sem + 2) - .5f)};
      const float z = cam.forward(p.x, p.y);
      if (z < -cam.distance - 170 || z > 2070) continue;
      const float lado = std::abs((p.x - cam.x) * cam.cs + (p.y - cam.y) * cam.sn);
      const float ancho = std::max(600 - g.left, g.right - 600);
      float r = 83 + 65 * ruido(sem + 3);
      // Soporte de la envolvente contra el lateral y el borde inferior de la vista.
      const float pendiente = ancho / cam.focal;
      const float fondo = cam.distance * cam.cp + z;
      if (lado > (fondo * cam.cp + cam.height * cam.sp) * pendiente +
                     1.30f * r * std::sqrt(1 + pendiente * pendiente * cam.cp * cam.cp)) continue;
      const float bajo = (900 - Camera::centroY) / cam.focal;
      if ((cam.height - 96) * (cam.cp - bajo * cam.sp) > (fondo + r * 1.30f) * (cam.sp + bajo * cam.cp))
        continue;
      for (const auto& c : g.v.ciudades)
        r = std::min(r, (std::hypot(c.x - p.x, c.y - p.y) - 192.f) / 1.30f);
      if (r < 42) continue;
      r = RadioIsla(p, r, g.v.ciudades);
      if (r < 42) continue;
      const float h = std::min(.39f * r, 13.f + 29.f * ruido(sem + 4));
      islas.push_back({p, distancia2(cam, p), r, h, sem, nullptr});
    }
  }
  for (const auto& c : g.v.ciudades)
    islas.push_back({{c.x, c.y}, distancia2(cam, {c.x, c.y}), 0, 0, 0, &c});
  std::sort(islas.begin(), islas.end(), [](const Isla& a, const Isla& b) { return a.distancia > b.distancia; });
  for (size_t i = first; i < islas.size(); ++i) {
    if (sizeof(ImDrawIdx) == 2 && g.d->VtxBuffer.Size > 54000) return i;
    const auto& a = islas[i];
    if (a.ciudad)
      g.city(*a.ciudad);
    else
      isla(g, a.p, a.radio, a.alto, a.sem, false);
  }
  const C bruma = g.campo.oscuro ? rgb(0x356071) : rgb(0xe5ff92);
  const float y = cam.horizonte();
  g.gradient({g.left, y}, {g.right, y + 184}, fade(bruma, .88f), fade(bruma, 0));
  if (g.campo.oscuro)
    g.gradient({g.left, y}, {g.right, 900}, fade(bruma, .31f), fade(rgb(0x100d2e), .24f));
  return 0;
}
}  // namespace namek
