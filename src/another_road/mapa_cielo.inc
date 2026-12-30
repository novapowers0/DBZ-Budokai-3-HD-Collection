// SPDX-License-Identifier: MIT
// Cúpula de vuelo. Direcciones del mundo, independientes de la posición del piloto.
namespace cielo {
using B = BiomaMapa;
struct Luz {
  C alto, medio, horizonte, sol, nube, sombra;
};

Luz paleta(const Canvas& g) {
  const B b = g.v.bioma;
  if (g.campo.oscuro) {
    if (b == B::NamekVerde)
      return {rgb(0x102749), rgb(0x235a72), rgb(0x356071), rgb(0xd2ffc5), rgb(0x6da4ad), rgb(0x244962)};
    if (g.campo.ocaso)
      return {rgb(0x655084), rgb(0xf18267), rgb(0xcf7861), rgb(0xfff1b1), rgb(0xffc171), rgb(0xad5364)};
    return {rgb(0x141946), rgb(0x35467b), rgb(0x514376), rgb(0xfbf9da), rgb(0x818bbc), rgb(0x323460)};
  }
  switch (b) {
    case B::Archipielago:
      return {rgb(0x999fee), rgb(0xbcc7fa), rgb(0xc9dcf2), rgb(0xfffaeb), rgb(0xfcfaff), rgb(0xd3d9fc)};
    case B::MetropoliOeste:
      return {rgb(0x6c9ce5), rgb(0xa6cefa), rgb(0xc9dcf2), rgb(0xfffce4), rgb(0xfdffff), rgb(0xc0d5f3)};
    case B::CanonRocoso:
      return {rgb(0x7495d3), rgb(0xf9cca5), rgb(0xffddb2), rgb(0xfff3c1), rgb(0xffedcd), rgb(0xe4b28e)};
    case B::NamekVerde:
      return {rgb(0x229753), rgb(0x9fe947), rgb(0xe5ff92), rgb(0xffffd6), rgb(0xe5ffb9), rgb(0x9ddf63)};
    case B::OtroMundoNubes:
      return {rgb(0x945ac1), rgb(0xffabb0), rgb(0xffeda0), rgb(0xfffbe0), rgb(0xfff0ac), rgb(0xe69571)};
    case B::MundoKaio:
      return {rgb(0x272366), rgb(0x6c57b9), rgb(0xb785dc), rgb(0xffede5), rgb(0xe4c1ff), rgb(0x956dc1)};
    default:
      return {rgb(0x779be8), rgb(0xb5cff9), rgb(0xc9dcf2), rgb(0xfffce4), rgb(0xffffff), rgb(0xc1d4ef)};
  }
}

// En el mar el último velo de la noche también tiñe la línea del horizonte.
C nieblaMarina(const EstadoCampo& campo) { return campo.ocaso ? rgb(0xffad76) : rgb(0x5674a0); }
C tinteNocturno(const EstadoCampo& campo) { return campo.ocaso ? rgb(0xab5249) : rgb(0x332e57); }

struct Firmamento {
  const Canvas& g;
  const Camera& cam = g.cam;
  const Luz luz = paleta(g);
  const float h = cam.horizonte();
  const float yaw = std::remainder(g.v.cam_yaw, tau);
  const float limite = std::atan(std::max(600 - g.left, g.right - 600) * cam.cp / cam.focal);
  const P uv = ImGui::GetFontTexUvWhitePixel();

  // Proyección de un rayo unitario en XZ. A altura cero coincide con el plano de fuga.
  P proyectar(float a, float altura) const {
    const float k = cam.focal / (cam.cp * std::cos(a) - cam.sp * altura);
    return {600 + k * std::sin(a), h - k * altura / cam.cp};
  }

  // Una reserva por forma. Los dos perfiles de cada tramo comparten vértices con el siguiente.
  void enlazar(unsigned i) const {
    for (unsigned k : {0u, 4u, 5u, 0u, 5u, 1u}) g.d->PrimWriteIdx(ImDrawIdx(i + k));
  }

  void astro(float rumbo, float altura, float radio, bool anillo) const {
    const float a = std::remainder(rumbo + yaw, tau);
    if (std::abs(a) > limite + 4 * radio || std::abs(a) > 1.28f) return;
    const P p = proyectar(a, altura);
    const float r = radio * cam.focal / (cam.cp * std::cos(a) - cam.sp * altura);
    const bool noche = g.campo.oscuro && !g.campo.ocaso;
    const float halo = noche ? 2.8f : 4.f;
    constexpr int n = 40;
    g.d->PrimReserve(n * 3, n + 1);
    const auto i = g.d->_VtxCurrentIdx;
    g.d->PrimWriteVtx(g.px(p), uv, fade(luz.sol, noche ? .28f : .52f));
    for (int j = 0; j < n; ++j) {
      // La aureola termina antes del mar.
      P q = radial(p, j * tau / n, r * halo);
      q.y = std::min(q.y, h);
      g.d->PrimWriteVtx(g.px(q), uv, fade(luz.sol, 0));
      g.d->PrimWriteIdx(ImDrawIdx(i));
      g.d->PrimWriteIdx(ImDrawIdx(i + 1 + j));
      g.d->PrimWriteIdx(ImDrawIdx(i + 1 + (j + 1) % n));
    }
    const bool planeta = anillo || g.v.bioma == B::NamekVerde;
    const C borde = fade(luz.sol, planeta ? .64f : .92f);
    g.dot(p, r, borde);
    if (planeta) {
      g.dot(offset(p, r * .18f, -r * .096f), r * .80f, fade(luz.medio, .64f));
      if (anillo) g.oval(p, r * 1.56f, .20f, fade(luz.sol, .75f), r * .048f);
    }
  }

  // Perfil de cúmulos en tres planos de luz. Los extremos de cada banco se afinan al viento.
  void nube(float rumbo, float altura, float ancho, float alto, int variante) const {
    const float a = std::remainder(rumbo + yaw, tau);
    if (std::abs(a) > limite + ancho) return;
    const bool oscuro = g.campo.oscuro && !g.campo.ocaso;
    const float opacidad = g.v.bioma == B::NamekVerde ? .46f : oscuro ? .44f : .76f;
    const float sesgo = (variante % 3 - 1) * .105f;
    const int pasos = alto < .025f ? 16 : 40;
    g.d->PrimReserve(12 * pasos, 4 * (pasos + 1));
    const auto inicio = g.d->_VtxCurrentIdx;
    const float lomo = .75f + .25f * phase(.72f + .417f * variante);
    for (int j = 0; j <= pasos; ++j) {
      const float u = 2.f * j / pasos - 1;
      const float x = variante % 2 ? -u : u;
      auto arco = [&](float centro, float r) {
        float z = (x - centro) / r;
        return std::sqrt(std::max(0.f, 1 - z * z));
      };
      const float base = 1 - x * x;
      const float cresta = std::max({.16f * base, .31f * arco(-.54f, .26f), .63f * arco(-.31f + sesgo, .23f),
                                     lomo * arco(.02f + sesgo, .30f), (.51f - 1.8f * sesgo) * arco(.37f + sesgo, .22f),
                                     .21f * arco(.56f, .26f)});
      const float altoSol = .12f * base + cresta;
      const float bajoSol = .19f * cresta + .27f * arco(.18f + sesgo, .32f) + .093f * arco(-.45f, .31f);
      const float angulo = std::clamp(a + ancho * u, -1.30f, 1.30f);
      const P p = proyectar(angulo, altura + alto * altoSol);
      const P q = proyectar(angulo, altura + alto * std::min(altoSol, bajoSol));
      const P r = proyectar(angulo, altura - alto * base * .14f);
      g.d->PrimWriteVtx(g.px(p), uv, fade(luz.nube, opacidad));
      g.d->PrimWriteVtx(g.px(q), uv, fade(luz.nube, opacidad * .82f));
      g.d->PrimWriteVtx(g.px(q), uv, fade(luz.sombra, opacidad));
      g.d->PrimWriteVtx(g.px(r), uv, fade(luz.sombra, opacidad * .47f));
      if (j < pasos) {
        enlazar(inicio + 4 * j);
        enlazar(inicio + 4 * j + 2);
      }
    }
  }

  void pintar(float top) const {
    const B b = g.v.bioma;
    const bool kaio = b == B::MundoKaio;
    const bool otro = b == B::OtroMundoNubes;
    const bool ocaso = g.campo.oscuro && g.campo.ocaso;
    const bool noche = g.campo.oscuro && !ocaso;
    const bool namek = b == B::NamekVerde;
    const bool costa = b == B::Archipielago;
    // El último tono enlaza con la niebla que dibuja el terreno al pie de la cúpula.
    const bool marOscuro = costa && g.campo.oscuro;
    const C agua = marOscuro                          ? nieblaMarina(g.campo)
                   : g.campo.oscuro && (otro || kaio) ? tinteNocturno(g.campo)
                                                      : luz.horizonte;
    const C aire = marOscuro ? tierra::mezcla(agua, tinteNocturno(g.campo), .31f) : agua;
    const float medio = top + (h - top) * .61f;
    g.gradient({g.left, top}, {g.right, medio}, luz.alto, luz.medio);
    g.gradient({g.left, medio}, {g.right, h}, luz.medio, luz.horizonte);
    if (noche || kaio) {
      for (int i = 0; i < 69; ++i) {
        const float angulo = std::remainder(tau * phase(i * .618034f) + yaw, tau);
        if (std::abs(angulo) > limite + .01f) continue;
        P p = proyectar(angulo, .068f + .317f * phase(.38f + i * .31917f));
        if (p.y > top - 4)
          g.dot(p, (i % 7 ? 1.1f : 1.83f) * cam.focal / 690, fade(paper, .35f + .54f * phase(.43f * i)));
      }
    }
    if (kaio)
      astro(-.39f, .164f, .077f, true);
    else if (namek) {
      astro(.49f, .211f, .045f, false);
      astro(.336f, .233f, .019f, false);
    } else if (noche || ocaso || otro || b == B::CanonRocoso) {
      astro(ocaso ? .423f : -.44f, ocaso ? .094f : .178f, ocaso ? .064f : .041f, false);
    }
    if (!kaio) {
      const float giro = namek ? .32f : costa ? -.19f : otro ? .27f : b == B::LlanuraTierra ? .44f : 0;
      const float fuerza = namek ? .38f : costa && !ocaso ? .52f : otro ? 1.45f : 1;
      for (int i = 0; i < 10; ++i) {
        const float a = i * (tau / 10) + .16f * std::sin(4.3f * i) - .205f + giro;
        nube(a, .081f + .119f * phase(i * .3702f), .245f + .152f * phase(i * .442f),
             (.052f + .064f * phase(i * .716f)) * fuerza, i);
        nube(a + .31f, .035f + .049f * phase(i * .641f), .18f + .078f * phase(i * .33f), otro ? .055f : .014f, i + 1);
      }
    }
    const float niebla = .135f * cam.focal;
    g.gradient({g.left, h - niebla}, {g.right, h}, fade(aire, 0), aire);
    g.gradient({g.left, h}, {g.right, h + niebla * 1.2f}, agua, fade(agua, 0));
    // En tierra el velo nocturno de la última lista de terreno arranca 120 unidades sobre el horizonte.
    if (g.campo.oscuro && tierra::continente(b))
      g.gradient({g.left, h - 202}, {g.right, h - 120}, fade(aire, 0), fade(aire, .32f));
  }
};
}  // namespace cielo
