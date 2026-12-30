// SPDX-License-Identifier: MIT
// Incluido dentro del espacio privado de mapa_render.cpp.
// Coordenadas X/Z del mapa. La altura solo interviene en la proyección.
namespace tierra {
bool continente(BiomaMapa b) {
  return b == BiomaMapa::LlanuraTierra || b == BiomaMapa::MetropoliOeste || b == BiomaMapa::CanonRocoso;
}

struct Vertice {
  float x, z, h;
};
enum class Material { Liso, Suelo, Rio };
struct Cara {
  Vertice a, b, c, d;
  C color;
  float fondo;
  Material material;
};
struct Grupo {
  P centro;
  float altura, radio, fondo;
  unsigned semilla;
  const CiudadVista* ciudad;
};

C mezcla(C a, C b, float t) {
  auto canal = [&](int n) {
    const float x = float((a >> n) & 255), y = float((b >> n) & 255);
    return C(x + t * (y - x) + .5f) << n;
  };
  return canal(0) | canal(8) | canal(16) | IM_COL32_A_MASK;
}
unsigned variacion(int i, int j) {
  unsigned n = unsigned(i) * 2246822519u + unsigned(j) * 3266489917u;
  n = (n ^ (n >> 16)) * 0x7feb352du;
  return n ^ (n >> 15);
}

struct Paisaje {
  const Canvas& g;
  const Camera& cam = g.cam;
  const bool canon = g.v.bioma == BiomaMapa::CanonRocoso;
  const bool metro = g.v.bioma == BiomaMapa::MetropoliOeste;
  const C aire = g.campo.oscuro ? (g.campo.ocaso ? rgb(0xcf7861) : rgb(0x514376))
                 : canon        ? rgb(0xffddb2)
                                : rgb(0xc9dcf2);
  std::vector<Cara> suelo;
  std::vector<Grupo> grupos;

  C neblina(C color, float profundidad) const {
    if (profundidad <= 260) return color;
    return mezcla(color, aire, .96f * ratio(profundidad - 260, 1450));
  }
  // El detalle usa el mismo recorte que la cara opaca. Las dos orillas
  // se encuentran en U=.5. El espejo en Z cae siempre en un perfil de la malla.
  void detalle(const Vertice* mundo, const P* pantalla, int n, Material mat) const {
    const bool rio = mat == Material::Rio;
    P uv[6];
    C tintes[6];
    bool visible = false;
    for (int i = 0; i < n; ++i) {
      auto [x, z, h] = mundo[i];
      const float peso = ratio(720 - cam.forward(x, z), 460);
      visible |= peso > 0;
      const float lateral = std::remainder(x - eje(0, z), ancho);
      // No plegar la textura dentro de un polígono ancho. La vía separa
      // los dos paños y los taludes ganan recorrido con la altura.
      float u;
      if (rio) {
        u = .5f + lateral / 160;
      } else if (canon) {
        u = (std::abs(lateral) + h * .85f) / 820;
      } else {
        const float calle = avenida(lateral > 0 ? 1 : -1, z);
        const float l = std::abs(lateral);
        u = l < calle ? l / calle : (720 - l) / (720 - calle);
      }
      const float v = std::abs(std::remainder(z / (paso * (rio ? 2 : 4)), 2.f));
      uv[i] = {std::clamp(u, 0.f, 1.f), v};
      tintes[i] = fade(rio ? rgb(0xd5faff) : canon ? rgb(0xffebdc) : rgb(0xeef9d4),
                       peso * (rio ? .57f : canon ? .32f : metro ? .52f : .56f));
    }
    if (!visible) return;
    auto* dl = g.d;
    for (int i = 2; i < n; ++i) {
      P a = pantalla[0], b = pantalla[i - 1], c = pantalla[i];
      if ((b.x - a.x) * (c.y - a.y) <= (b.y - a.y) * (c.x - a.x)) continue;
      dl->PrimReserve(3, 3);
      for (int j : {0, i - 1, i}) dl->PrimVtx(g.px(pantalla[j]), uv[j], tintes[j]);
    }
  }

  // Recortar también los segmentos que cruzan el ojo al virar sobre un puente.
  void cara(Vertice a, Vertice b, Vertice c, Vertice d, C color, bool exterior = false,
            Material mat = Material::Liso) const {
    const Vertice p[] = {a, b, c, d};
    P pantalla[6];
    Vertice mundo[6];
    int n = 0;
    auto recorte = [&](Vertice q) {
      return cam.cp * (cam.distance * cam.cp + cam.forward(q.x, q.z)) + cam.sp * (cam.height - q.h) - 25;
    };
    auto poner = [&](Vertice q, float depth) {
      const float k = cam.focal / depth;
      if (mat != Material::Liso) mundo[n] = q;
      pantalla[n++] = {600 + ((q.x - cam.x) * cam.cs + (q.z - cam.y) * cam.sn) * k,
                       cam.horizonte() + (cam.height - q.h) * k / cam.cp};
    };
    float prev = recorte(d);
    for (int i = 0; i < 4; i++) {
      const auto q = p[i], r = p[(i + 3) % 4];
      const float f = recorte(q);
      if ((f < 0) != (prev < 0)) {
        const float k = prev / (prev - f);
        poner({std::lerp(r.x, q.x, k), std::lerp(r.z, q.z, k), std::lerp(r.h, q.h, k)}, 25);
      }
      if (f >= 0) poner(q, f + 25);
      prev = f;
    }
    if (n < 3) return;
    float x0 = g.right + 1, x1 = g.left - 1, y0 = 901, y1 = -1;
    for (int i = 0; i < n; i++) {
      auto q = pantalla[i];
      x0 = std::min(x0, q.x);
      x1 = std::max(x1, q.x);
      y0 = std::min(y0, q.y);
      y1 = std::max(y1, q.y);
    }
    if (x1 < g.left || x0 > g.right || y1 < 0 || y0 > 900) return;
    if (mat != Material::Liso) return detalle(mundo, pantalla, n, mat);
    if (exterior) {
      // Las bandas de pendiente variable no siempre son coplanarias.
      auto frente = [&](P v, P w) {
        const P u = pantalla[0];
        return (v.x - u.x) * (w.y - u.y) > (v.y - u.y) * (w.x - u.x);
      };
      if (n != 4 || !frente(pantalla[1], pantalla[2]) || !frente(pantalla[2], pantalla[3])) {
        for (int i = 2; i < n; i++)
          if (frente(pantalla[i - 1], pantalla[i])) g.tri(pantalla[0], pantalla[i - 1], pantalla[i], color);
        return;
      }
    }
    if (n == 4)
      g.d->AddQuadFilled(g.px(pantalla[0]), g.px(pantalla[1]), g.px(pantalla[2]), g.px(pantalla[3]), color);
    else
      for (int i = 2; i < n; i++) g.tri(pantalla[0], pantalla[i - 1], pantalla[i], color);
  }

  // Dos cordilleras fijas más allá de los límites jugables. Los picos del
  // primer cordón se desplazan respecto al segundo al cruzar el mapa.
  void sierras() const {
    for (int capa = 0; capa < 2; capa++) {
      const int n = capa ? 83 : 59;
      auto punto = [&](int i) {
        const unsigned k = variacion(i % n, capa);
        const float a = tau * (i % n) / n, r = (capa ? 3180 : 4350) + float(k % 320);
        float h = (capa ? 85 : 180) + float((k >> 12) % (capa ? 205 : 385));
        h *= .86f + .28f * std::cos(a * 7);
        h *= canon ? .77f : .63f;
        if (canon) h += 70;
        if (canon && i % 4 == 1) h += 135;
        return Vertice{r * std::cos(a), r * std::sin(a), h};
      };
      for (int i = 0; i < n; i++) {
        const auto a = punto(i), b = punto(i + 1);
        if (std::max(cam.forward(a.x, a.z), cam.forward(b.x, b.z)) < 0) continue;
        C roca = canon ? (capa ? rgb(0xb76750) : rgb(0xcf8e70)) : (capa ? rgb(0x58889b) : rgb(0x82a6c4));
        roca = mezcla(roca, aire, capa ? .43f : .65f);
        C tono = mezcla(roca, aire, b.h > a.h ? .56f : .29f);
        Vertice pie{a.x, a.z, -460}, fin{b.x, b.z, -460};
        if (canon) {
          Vertice filo{std::lerp(a.x, b.x, .54f), std::lerp(a.z, b.z, .54f), a.h - 6};
          cara(a, filo, fin, pie, tono);
          cara(filo, b, fin, fin, mezcla(roca, aire, .69f));
        } else {
          Vertice filo{std::lerp(a.x, b.x, .68f), std::lerp(a.z, b.z, .68f), 18};
          cara(a, b, filo, filo, tono);
          cara(a, filo, fin, pie, mezcla(roca, aire, .16f));
          cara(filo, b, fin, fin, mezcla(roca, aire, .48f));
        }
      }
    }
  }

  bool libre(float x, float z, float radio) const {
    for (auto& c : g.v.ciudades)
      if ((c.x - x) * (c.x - x) + (c.y - z) * (c.y - z) < radio * radio) return false;
    return true;
  }
  // Cada perfil comparte sus dos extremos con los vecinos. En el cañón las
  // paredes retroceden y bajan en los pasos que comunican dos cauces.
  static constexpr float paso = 64, ancho = 1440;
  float eje(int j, float z) const {
    return ancho * j + (canon ? 553.f : 87.f) + 171 * std::sin(.0039f * z + .75f) + 62 * std::sin(.007f * z - .4f);
  }
  float avenida(int lado, float z) const { return 295 + 84 * std::cos(.0062f * z + lado * .83f); }
  void banda(Vertice a, Vertice b, Vertice c, Vertice d, C col, Material material) {
    const float x = (a.x + b.x + c.x + d.x) * .25f, z = (a.z + b.z + c.z + d.z) * .25f;
    const float f = cam.forward(x, z);
    if (f < -cam.distance - 100 || f > 2100) return;
    const float lateral = std::abs((x - cam.x) * cam.cs + (z - cam.y) * cam.sn);
    const float margen = .55f * (std::max({a.x, b.x, c.x, d.x}) - std::min({a.x, b.x, c.x, d.x}) + paso);
    if (lateral > (g.right - g.left) * .5f / cam.focal * (f + cam.distance + 80 + margen) + margen) return;
    suelo.push_back({a, b, c, d, neblina(col, f), f, material});
  }
  void tramo(int j, int i, int lado) {
    const float z = i * paso;
    const unsigned sem = variacion(i, j * 2 + (lado > 0));
    // Descartar el medio valle entero antes de calcular sus estratos.
    const float centro = eje(j, z) + lado * ancho * .25f;
    const float prof = cam.forward(centro, z + paso * .5f);
    const float radio = 425;
    if (prof < -cam.distance - radio || prof > 2250 + radio) return;
    if (std::abs((centro - cam.x) * cam.cs + (z + paso * .5f - cam.y) * cam.sn) >
        (g.right - g.left) * .5f / cam.focal * (prof + cam.distance + radio + 100) + radio)
      return;
    const auto punto = [&](float t, float x, float h) { return Vertice{eje(j, t) + lado * x, t, h}; };
    const float fin = z + paso;
    Vertice a = punto(z, 0, 0), b = punto(fin, 0, 0);
    auto hasta = [&](float x, float y, float h, float k, C color, Material mat = Material::Liso) {
      Vertice p = punto(z, x, h), q = punto(fin, y, k);
      if (lado > 0)
        banda(a, p, q, b, color, mat);
      else
        banda(b, q, p, a, color, mat);
      a = p;
      b = q;
    };
    auto recta = [&](float x, float h, C c, Material mat = Material::Liso) { hasta(x, x, h, h, c, mat); };
    if (canon) {
      auto perfil = [&](float t, int fila) {
        const unsigned n = variacion(fila, j * 13 + lado);
        float onda = std::sin(.009f * t + lado * 1.7f + j) + .45f * std::cos(.021f * t - j);
        float pie = 189 + 56 * onda + float(n % 39);
        float h = 74 + 18 * std::sin(.013f * t + lado) + float(n % 12);
        h *= .28f + .72f * ratio(std::abs(std::sin(t * .0046f + .81f * lado + j)), .51f);
        for (auto& c : g.v.ciudades)
          if (std::abs(c.y - t) < 280)
            h *= .15f + .85f * ratio(std::hypot(c.x - eje(j, t) - lado * (pie + 64), c.y - t) - 110, 135);
        return P{pie, h};
      };
      auto l = perfil(z, i), r = perfil(fin, i + 1);
      const float luz = std::clamp(.46f + lado * (.2f + (r.x - l.x) * .008f), 0.f, 1.f);
      auto estrato = [&](float x, float h, unsigned sombra, unsigned sol) {
        hasta(l.x + x, r.x + x, 6 + l.y * h, 6 + r.y * h, mezcla(rgb(sombra), rgb(sol), luz), Material::Suelo);
      };
      float u = 29 + 9 * std::sin(z * .013f + lado), v = 29 + 9 * std::sin(fin * .013f + lado);
      hasta(u, v, 0, 0, rgb(0x278eb2), Material::Rio);
      hasta(u + 7, v + 7, 1, 1, rgb(0x93d8c0), Material::Rio);
      hasta(u + 24, v + 24, 3, 3, rgb(0xf6c574));
      estrato(-37, 0, 0xe39c57, 0xeeb266);
      estrato(-16, .04f, 0xcd7846, 0xe8a454);
      estrato(0, .14f, 0xa55741, 0xd78b50);
      estrato(12, .42f, 0x743746, 0xbb5d39);
      estrato(16, .46f, 0x9b4838, 0xf6ad62);
      estrato(44, .5f, 0xd57a46, 0xffbf69);
      estrato(46, .57f, 0x70343a, 0xb24b2b);
      estrato(50, .86f, 0x923d3c, 0xe47138);
      estrato(51, .89f, 0x82333b, 0xcb623a);
      estrato(52, .95f, 0x502e3c, 0x98412e);
      estrato(56, 1, 0xc97a47, 0xffce73);
      estrato(127, 1.04f, 0xe28b4d, 0xf7a957);
      estrato(183, 1.12f, 0xb85d41, 0xdf8245);
      // Segunda divisoria quebrada. Los portillos se abren hasta el collado
      // en lugar de repetir mesas aisladas en el fondo del valle.
      auto divisoria = [&](float t, int fila) {
        const unsigned k = variacion(fila, j * 37 + lado);
        float pie = 506 + 23 * std::sin(.014f * t + lado) + float(k % 21);
        const float h = ratio(std::sin(.011f * t + j + lado) + .23f * std::cos(.036f * t), .78f);
        return P{pie, h * (37 + k % 24)};
      };
      auto m = divisoria(z, i), n = divisoria(fin, i + 1);
      const float ha = 43 + 11 * std::sin(z * .008f + j + lado), hb = 43 + 11 * std::sin(fin * .008f + j + lado);
      hasta(m.x, n.x, ha, hb, rgb(0xe69751), Material::Suelo);
      hasta(m.x + 28, n.x + 28, ha + m.y * .34f, hb + n.y * .34f, mezcla(rgb(0xc36840), rgb(0xf6a04c), luz));
      hasta(m.x + 34, n.x + 34, ha + m.y, hb + n.y, mezcla(rgb(0x883b3a), rgb(0xd96834), luz));
      hasta(m.x + 63, n.x + 63, ha + m.y + 2, hb + n.y + 2, rgb(0xffbb60), Material::Suelo);
      hasta(m.x + 82, n.x + 82, ha + m.y * .49f, hb + n.y * .49f, mezcla(rgb(0xd06637), rgb(0x893837), luz));
      hasta(720, 720, 39 + 19 * std::cos(z * .013f), 39 + 19 * std::cos(fin * .013f), rgb(0xd6844c), Material::Suelo);
      return;
    }
    const float rio = metro ? 68 : 47;
    recta(rio - 12, 0, rgb(0x2585c2), Material::Rio);
    recta(rio, 0, rgb(0x52c5d6), Material::Rio);
    recta(rio + 4, 1, rgb(0xc0ebe1));
    recta(rio + 13, metro ? 12 : 5, metro ? rgb(0x50687d) : rgb(0xbb8b51));
    recta(rio + 22, 12, metro ? rgb(0xffedc4) : rgb(0xe8cb77));
    const float u = avenida(lado, z), v = avenida(lado, fin);
    auto via = [&](float dx, C c, Material mat = Material::Liso) { hasta(u + dx, v + dx, 12, 12, c, mat); };
    const C parque = metro ? rgb(0x83b96c) : rgb(0x82ad37);
    if (metro) {
      recta(112, 12, rgb(0x7bb77a), Material::Suelo);
      via(-30, rgb(0xc2cec0));
      via(-23, rgb(0xf8e8c1));
      via(-2, rgb(0x4c6375));
      via(2, rgb(0xffc763));
      via(23, rgb(0x4c6375));
      via(30, rgb(0xf8e8c1));
      via(155, rgb(0xb4c5bd));
      via(165, rgb(0xf8e8c1));
      via(191, rgb(0x587282));
      via(196, rgb(0xf8e8c1));
      via(285, rgb(0xb7c797), Material::Suelo);
      recta(672, 12, parque, Material::Suelo);
      recta(720, 12, rgb(0x94c177), Material::Suelo);
    } else {
      auto loma = [&](float t, float x) {
        return 15 + (10 + 8 * std::sin(.008f * t + lado)) * (1 + std::cos(t * .013f + x * .014f + j));
      };
      via(-9, parque, Material::Suelo);
      via(9, rgb(0xe9ca81));
      hasta(u + 93, v + 93, loma(z, 330), loma(fin, 330), rgb(0x96b93c), Material::Suelo);
      hasta(515, 515, loma(z, 515), loma(fin, 515), rgb(0x83b347), Material::Suelo);
      hasta(615, 615, loma(z, 615), loma(fin, 615), rgb(0x719f39), Material::Suelo);
      recta(720, 18, rgb(0x96b847), Material::Suelo);
    }
    if (!metro && (i % 6 == 0 || sem % 5 == 0)) return;
    auto grupo = [&](float x, float f, float radio, float h, unsigned k) {
      auto p = punto(z + f * paso, x, h);
      float fondo = cam.forward(p.x, p.z);
      if (fondo > 1700 || fondo < -cam.distance || !libre(p.x, p.z, 135 + radio)) return;
      const Point q = cam.project(p.x, p.z, h + 37);
      if (!q || q.p.x < g.left - 100 * q.k || q.p.x > g.right + 100 * q.k || q.p.y > 900 + 150 * q.k) return;
      if (fondo > 1150 && radio < 19) return;
      grupos.push_back({{p.x, p.z}, h, radio, fondo, k, nullptr});
    };
    const float av = std::lerp(u, v, .5f);
    if (metro) {
      // Dejar libres los accesos a los puentes.
      if ((i % 8 + 8) % 8 == 0 || (i % 8 + 8) % 8 == 7) return;
      if (i % 2 == 0 && sem % 5) grupo(av + 82, .5f, 26 + sem % 13, 12, sem);
      if (i % 2 && av > 255 && sem % 3) grupo((av + 84) * .5f, .5f, 23 + sem % 11, 12, sem >> 5);
      if (i % 3 == 0) grupo(av + 258, .5f, 30, 12, sem >> 2);
      // Grupos residenciales de altura escalonada y parques al exterior.
      if ((sem & 3) != 0 && av < 340 && i % 2 != 0) {
        grupo(av + 315, .27f, 21, 12, (sem >> 3) | 1);
        grupo(av + 340, .84f, 16, 12, sem >> 8);
      }
      if (sem % 3 == 0) {
        grupo(675, .18f, 14, 12, sem);
        grupo(695, .56f, 11, 12, sem >> 5);
        grupo(663, .74f, 12, 12, sem >> 9);
      }
      if (sem % 3 == 1) grupo(103, .35f, 12, 12, sem);
    } else {
      grupo(118 + sem % 55, .5f, 18 + sem % 8, 12, sem);
      if (sem % 3 == 1) {
        grupo(93, .15f, 14, 12, sem >> 4);
        grupo(109, .79f, 16, 12, sem >> 7);
      }
      if (sem % 3) grupo(av - 54, .7f, 17, 12, sem >> 3);
    }
  }

  void puente(int j, int i) const {
    const float z = i * paso, x = eje(j, z), f = cam.forward(x, z);
    if (f > 2048 || f < -cam.distance - 620) return;
    auto tablero = [&](float u, float v, float h, float k, float w, C col) {
      cara({x + u, z - w, h}, {x + v, z - w, k}, {x + v, z + w, k}, {x + u, z + w, h}, neblina(col, f));
    };
    for (int lado : {-1, 1}) {
      const float salida = lado * (avenida(lado, z) + 190);
      for (float l : {-1.f, 1.f}) {
        float t = z + l * 19;
        cara({x, t, 14}, {x + lado * 100, t, 7}, {x + lado * 100, t, 14}, {x, t, 22}, neblina(rgb(0x314e63), f));
      }
      tablero(lado * 100, salida, 14, 12, 19, rgb(0xffe6af));
      tablero(lado * 100, salida, 14, 12, 15, rgb(0x54677a));
      tablero(0, lado * 100, 22, 14, 19, rgb(0xffc15e));
      tablero(0, lado * 100, 22, 14, 15, rgb(0x425969));
      tablero(0, lado * 100, 22, 14, 1, rgb(0xfff0bc));
    }
    // El cruce principal se reconoce por sus dos pórticos y tirantes.
    if (i != 0 || j != 0 || f > 1550 || !libre(x, z, 230)) return;
    for (int lado : {-1, 1}) {
      const float u = x + lado * 65;
      for (float l : {-1.f, 1.f}) {
        float t = z + l * 20;
        for (int e : {-1, 1})
          for (int k = 1; k <= 3; k++) {
            auto a = cam.project(u, t, 91 - 6 * k),
                 b = cam.project(u + e * k * 21, t, 22 - .08f * std::abs(u + e * k * 21 - x));
            if (a && b) g.line(a.p, b.p, neblina(rgb(0xfff2bb), f), std::clamp(a.k, 1.f, 3.f));
          }
        cara({u - 5, t, 0}, {u + 5, t, 0}, {u + 3, t, 88}, {u - 3, t, 88}, neblina(rgb(0xff7c39), f));
        cara({u + 3, t, 88}, {u + 5, t, 0}, {u + 5, t + 6, 0}, {u + 3, t + 6, 88}, neblina(rgb(0x923c37), f));
      }
      cara({u - 3, z - 20, 86}, {u - 3, z + 26, 86}, {u + 3, z + 26, 92}, {u + 3, z - 20, 92},
           neblina(rgb(0xffc859), f));
    }
  }

  // Fachadas de revolución. Los anillos de cada piso comparten aristas y
  // solo se envían las caras orientadas al observador.
  void barrio(const Grupo& o) const {
    const P p = o.centro;
    const unsigned seed = o.semilla;
    const float R = o.radio;
    const bool arbol = !metro || R < 16;
    const bool cerca = o.fondo < 580;
    const bool bloque = !arbol && (R <= 21 || seed % 5 == 2);
    // A esa escala solo se distinguen la copa, el alero y la franja acristalada.
    if (o.fondo > 970) {
      const float h = arbol           ? R * 2.35f
                      : bloque        ? (R <= 21 ? 23.f + seed % 29 : 64.f + seed % 60)
                      : seed % 7 == 0 ? 112.f
                      : seed % 3 == 0 ? 23.f
                                      : 43.f + seed % 48;
      const auto a = cam.project(p.x, p.y, o.altura), b = cam.project(p.x, p.y, o.altura + h);
      if (!a || !b) return;
      const float w = R * b.k * .87f;
      if (arbol) {
        g.tri(offset(a.p, -w, 0), b.p, offset(a.p, w, 0), neblina(rgb(0x509044), o.fondo));
      } else {
        const C pared = neblina(rgb(0xb7c9c4), o.fondo);
        const C cristal = neblina(g.campo.oscuro ? rgb(0xffcc66) : rgb(0x356482), o.fondo);
        g.d->AddQuadFilled(g.px(offset(a.p, -w, 0)), g.px(offset(b.p, -w, 0)), g.px(offset(b.p, w, 0)),
                           g.px(offset(a.p, w, 0)), pared);
        g.line(offset(b.p, -w, 2), offset(b.p, w, 2), cristal, std::max(1.f, w * .45f));
        if (!bloque)
          g.tri(offset(b.p, -w, 0), offset(b.p, 0, -.6f * w), offset(b.p, w, 0), neblina(rgb(0xffad5c), o.fondo));
      }
      return;
    }
    const int n = bloque ? 4 : cerca ? (arbol ? 6 : 10) : 6;
    P dir[10];
    float luzCara[10];
    for (int k = 0; k < n; k++) {
      float a = k * tau / n + (bloque ? .785398f : 0);
      dir[k] = radial({}, a, R);
      luzCara[k] = .5f - .42f * std::cos(a + tau / (2 * n)) + .18f * std::sin(a + tau / (2 * n));
    }
    auto tinta = [&](C c) { return neblina(c, o.fondo); };
    Vertice base[10], techo[10];
    auto anillo = [&](Vertice* q, float h, float r) {
      for (int k = 0; k < n; k++) {
        const P a = offset(p, dir[k].x * r, dir[k].y * r);
        q[k] = {a.x, a.y, o.altura + h};
      }
    };
    anillo(base, 0, 1);
    if (cerca) {
      auto pie = cam.project(p.x, p.y, o.altura);
      if (pie)
        for (int k = 0; k < n; k++) {
          auto a = base[k], b = base[(k + 1) % n];
          a.x += R * .49f;
          b.x += R * .49f;
          a.z += R * .24f;
          b.z += R * .24f;
          cara(a, b, {p.x, p.y, o.altura}, {p.x, p.y, o.altura}, rgb(0x163347, 76));
        }
    }
    auto piso = [&](float h, float r, C luz, C sombra) {
      anillo(techo, h, r);
      for (int k = 0; k < n; k++) {
        const int l = (k + 1) % n;
        const float sol = luzCara[k];
        cara(base[k], base[l], techo[l], techo[k], tinta(mezcla(sombra, luz, sol)), true);
      }
      std::copy_n(techo, n, base);
    };
    C remate;
    if (arbol) {
      const float h = R * (1.18f + .36f * (seed % 4));
      anillo(base, 0, .14f);
      piso(h * .44f, .13f, rgb(0xac733e), rgb(0x674735));
      piso(h * .54f, .96f, rgb(0x528839), rgb(0x215341));
      piso(h, .83f, rgb(0x73bc40), rgb(0x316747));
      piso(h + R * .61f, .39f, rgb(0xbad951), rgb(0x5ca042));
      remate = rgb(0xb5dc55);
    } else {
      const bool aguja = !bloque && seed % 7 == 0, cupula = !bloque && !aguja && seed % 3 == 0;
      const float h = bloque   ? (R <= 21 ? 23.f + seed % 29 : 64.f + seed % 60)
                      : cupula ? 23.f
                      : aguja  ? 112.f
                               : 43.f + seed % 48;
      const C blanco = rgb(0xfff8d7), sombra = rgb(0x668298);
      const C vidrio = g.campo.oscuro ? rgb(0xffcf6c) : rgb(0x25759a);
      const C oscuro = g.campo.oscuro ? rgb(0xc2744a) : rgb(0x172f4a);
      remate = seed % 4 == 0 ? rgb(0xef6746) : seed % 4 == 1 ? rgb(0xffb832) : seed % 4 == 2 ? rgb(0x61d3cd) : blanco;
      if (cerca) piso(5, 1.05f, rgb(0x52667c), rgb(0x273b58));
      if (bloque) {
        const C pared = seed % 2 ? rgb(0xffe6af) : rgb(0xace1da);
        const int pisos = cerca ? int(h / 24) + 1 : 1;
        for (int k = 1; k <= pisos; k++) {
          piso(h * (k - .38f) / pisos, 1, pared, sombra);
          piso(h * (k - .09f) / pisos, 1, vidrio, oscuro);
        }
        piso(h, 1.09f, blanco, sombra);
        piso(h + 2, 1.09f, rgb(0x6a8c9b), oscuro);
        remate = blanco;
      } else {
        const float r = aguja ? .43f : cupula ? 1.f : .8f;
        if (cerca && !cupula) {
          piso(h * .31f, r, blanco, sombra);
          piso(h * .47f, r, vidrio, oscuro);
        }
        piso(h * .68f, r, blanco, sombra);
        piso(h * .72f, aguja ? 1.12f : r, remate, sombra);
        piso(h * .89f, aguja ? 1.08f : r, vidrio, oscuro);
        piso(h, aguja ? .84f : r * .96f, blanco, sombra);
        if (cupula) {
          piso(h + R * .52f, .72f, remate, mezcla(remate, sombra, .55f));
          piso(h + R * .71f, .38f, mezcla(remate, blanco, .38f), remate);
        } else {
          piso(h + R * .26f, r * .85f, remate, mezcla(remate, sombra, .55f));
          piso(h + R * .41f, r * .51f, mezcla(remate, blanco, .36f), remate);
        }
        const auto top = cam.project(p.x, p.y, o.altura + h + R * .41f);
        const auto tip = cam.project(p.x, p.y, o.altura + h + R * 1.36f);
        if (aguja && top && tip) g.line(top.p, tip.p, tinta(rgb(0x243b52)), std::max(1.f, 2 * top.k));
      }
    }
    for (int k = 1; k + 1 < n; k++) cara(base[0], base[k], base[k + 1], base[k + 1], tinta(remate), true);
  }

  // Zócalo de los edificios de misión. Mantener el plano de apoyo a 26
  // y los radios de señalización originales, incluso sobre el cauce.
  void plaza(P p) const {
    constexpr float contorno[][2] = {{-96, -62}, {-45, -99}, {65, -89}, {105, -52},
                                     {100, 51},  {52, 95},   {-78, 82}, {-104, 40}};
    const float f = cam.forward(p.x, p.y);
    auto vert = [&](int i, float r, float h) {
      const auto& q = contorno[i % 8];
      return Vertice{p.x + r * q[0], p.y + r * q[1], h};
    };
    for (int i = 0; i < 8; i++) {
      auto a = vert(i, 1, 26), b = vert(i + 1, 1, 26);
      cara(vert(i, 1.22f, 0), vert(i + 1, 1.22f, 0), vert(i + 1, 1.07f, 21), vert(i, 1.07f, 21),
           neblina(canon   ? rgb(0xb86243)
                   : metro ? rgb(0x567985)
                           : rgb(0x618b47),
                   f),
           true);
      cara(vert(i, 1.07f, 21), vert(i + 1, 1.07f, 21), b, a,
           neblina(canon   ? rgb(0x883b32)
                   : metro ? rgb(0x354763)
                           : rgb(0xa6c65a),
                   f),
           true);
      cara(a, b, vert(i + 1, .89f, 26), vert(i, .89f, 26), neblina(canon ? rgb(0xffbf67) : rgb(0xffeda9), f));
      cara(vert(i, .89f, 26), vert(i + 1, .89f, 26), {p.x, p.y, 26}, {p.x, p.y, 26},
           neblina(canon   ? rgb(0xe79c51)
                   : metro ? rgb(0xa6c0bc)
                           : rgb(0x98be52),
                   f));
    }
  }

  size_t pintar(size_t inicio) {
    const int ix = int(std::round((cam.x - (canon ? 553 : 87)) / ancho)), iz = int(std::floor(cam.y / paso));
    if (!inicio) sierras();
    suelo.reserve(3500);
    grupos.reserve(260);
    for (int j = ix - 2; j <= ix + 2; j++)
      for (int i = iz - 38; i <= iz + 38; i++)
        for (int lado : {-1, 1}) tramo(j, i, lado);
    for (auto& c : g.v.ciudades) grupos.push_back({{c.x, c.y}, 26, 139, cam.forward(c.x, c.y), 0, &c});
    auto lejos = [](auto& a, auto& b) { return a.fondo > b.fondo; };
    std::sort(suelo.begin(), suelo.end(), lejos);
    std::sort(grupos.begin(), grupos.end(), lejos);
    // El índice de reanudación pertenece al flujo completo. Las capas hijas
    // de ImGui no deben volver a pintar el suelo por encima de la ciudad.
    size_t index = 0;
    auto lleno = [&]() { return sizeof(ImDrawIdx) == 2 && g.d->VtxBuffer.Size > 57000; };
    const auto agua = TexturaAR("fondo_1");
    // Pintar por franjas de profundidad, conservando el orden de las laderas
    // dentro de cada material. Completar la franja antes de cambiar de lista.
    while (index < suelo.size()) {
      if (index >= inicio && lleno()) return index;
      const size_t primero = index;
      const float limite = suelo[index].fondo - (canon ? 48.f : 128.f);
      do {
        const auto& q = suelo[index];
        if (index >= inicio) cara(q.a, q.b, q.c, q.d, q.color, true);
        ++index;
      } while (index < suelo.size() && index - primero < 192 && suelo[index].fondo > limite);
      if (index <= inicio || suelo[index - 1].fondo > 900) continue;
      auto pintarMaterial = [&](Material mat, ImTextureID tex) {
        if (!tex) return;
        g.d->PushTexture(tex);
        for (size_t i = std::max(primero, inicio); i < index; ++i) {
          const auto& q = suelo[i];
          if (q.material == mat) cara(q.a, q.b, q.c, q.d, q.color, true, mat);
        }
        g.d->PopTexture();
      };
      pintarMaterial(Material::Rio, agua);
      pintarMaterial(Material::Suelo, g.cap);
    }
    if (metro) {
      for (int j = ix - 2; j <= ix + 2; j++)
        for (int i = iz - 38; i <= iz + 38; i++)
          if (i % 8 == 0) {
            if (index >= inicio) {
              if (lleno()) return index;
              puente(j, i);
            }
            ++index;
          }
    }
    for (auto& o : grupos) {
      if (index >= inicio) {
        if (lleno()) return index;
        if (o.ciudad)
          g.city(*o.ciudad);
        else
          barrio(o);
      }
      ++index;
    }
    if (g.campo.oscuro)
      g.gradient({g.left, cam.horizonte() - 120}, {g.right, 900}, fade(aire, .32f), fade(rgb(0x100d2e), .44f));
    return 0;
  }
};
}  // namespace tierra
