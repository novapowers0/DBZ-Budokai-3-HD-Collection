// SPDX-License-Identifier: MIT
#include <rex/cvar.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/presenter.h>

#include <algorithm>
#include <cmath>

#include "../launcher/ui_kit.h"
#include "../ingame/game_style.h"
#include "../ingame/native_ui.h"
#include "../launcher/settings.h"
#include "../region.h"
#include "chrome_afs.h"
#include <future>
#include "ui.h"
namespace dbz3::vuelo_du::nativo::escena {
bool PedirPortada();
bool PortadaDisponible();
}  // namespace dbz3::vuelo_du::nativo::escena
namespace dbz3::another_road::portada {
using Color = ImU32;
constexpr float tau = 6.283185307f;
constexpr Color rgb(unsigned c, int a = 255) { return IM_COL32(c >> 16, (c >> 8) & 255, c & 255, a); }
Color mez(Color a, Color b, float t) {
  t = std::clamp(t, 0.f, 1.f);
  auto canal = [&](int k) { return int(((a >> k) & 255) * (1 - t) + ((b >> k) & 255) * t); };
  return IM_COL32(canal(0), canal(8), canal(16), canal(24));
}
// Las distancias son medidas en la dirección de la cámara. El plano de dibujo de
// 1280x720 solo sirve para componer la vista inicial. La cámara se mueve en el mundo.
struct Punto {
  float x, y, z;
};
struct Vertice {
  Punto mundo;
  ImVec2 uv;
  Color c;
};
struct Valle {
  std::vector<Vertice> v;
  size_t inicioSombra = 0;
  unsigned semilla = 832;
  float azar() {
    semilla = 1664525u * semilla + 1013904223u;
    return (semilla >> 8) * (1.f / 16777216);
  }
  float r(float a, float b) { return a + (b - a) * azar(); }
  void poner(Punto p, Color c) {
    v.push_back({{(p.x - 640) * p.z / 1440, (360 - p.y) * p.z / 1440, p.z}, ImVec2(p.x / 260, p.y / 260), c});
  }
  void tri(Punto a, Punto b, Punto c, Color ca, Color cb, Color cc) {
    poner(a, ca);
    poner(b, cb);
    poner(c, cc);
  }
  void tri(Punto a, Punto b, Punto c, Color k) { tri(a, b, c, k, k, k); }
  void cara(Punto a, Punto b, Punto c, Punto d, Color k, Color l) {
    tri(a, b, c, k, k, l);
    tri(a, c, d, k, l, l);
  }
  void rect(float x, float y, float w, float h, float z, Color a, Color b) {
    cara({x, y, z}, {x + w, y, z}, {x + w, y + h, z}, {x, y + h, z}, a, b);
  }
  void trazo(Punto a, Punto b, float w, Color k) {
    const float dx = b.x - a.x, dy = b.y - a.y, n = w * .5f / std::max(.01f, std::hypot(dx, dy)), u = dy * n,
                h = -dx * n;
    cara({a.x + u, a.y + h, a.z}, {b.x + u, b.y + h, b.z}, {b.x - u, b.y - h, b.z}, {a.x - u, a.y - h, a.z}, k, k);
  }
  void disco(float x, float y, float w, float h, float z, Color k, Color l, int n = 12, float rug = 0) {
    Punto p{x + w, y, z};
    for (int i = 1; i <= n; ++i) {
      float a = tau * i / n, rad = i == n ? 1 : 1 + r(-rug, rug);
      Punto q{x + w * std::cos(a) * rad, y + h * std::sin(a) * rad, z};
      tri({x, y, z}, p, q, k, l, l);
      p = q;
    }
  }
  void pintar(ImTextureID papel, ImVec2 centro, float s, float t, float viento = 0, bool conSombra = true) const {
    const float dx = .22f * std::sin(.46f * t), dy = .085f * std::sin(.59f * t), dz = .13f * std::sin(.32f * t);
    const size_t total = conSombra ? v.size() : inicioSombra;
    for (size_t j = 0; j < total;) {
      int n = int(std::min<size_t>(total - j, 54000));
      char id[64];
      std::snprintf(id, sizeof(id), "##arvalle%p_%u", (const void*)this, unsigned(j));
      ImGui::SetNextWindowPos({0, 0});
      ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
      ImGui::Begin(id, nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
      auto* dl = ImGui::GetWindowDrawList();
      dl->PushClipRectFullScreen();
      dl->PushTextureID(papel);
      dl->PrimReserve(n, n);
      for (int i = 0; i < n; ++i) {
        const auto& a = v[j++];
        const Punto& p = a.mundo;
        float f = 1440 * s / (p.z - dz);
        dl->PrimVtx({centro.x + (p.x - dx) * f + s * (dx * 31 + viento), centro.y - (p.y - dy) * f - s * dy * 31}, a.uv,
                    a.c);
      }
      dl->PopTextureID();
      dl->PopClipRect();
      ImGui::End();
    }
  }
  // Las orillas de la nube se desvanecen en una banda de triángulos.
  void vapor(float x, float y, float w, float h, float z, Color centro, Color borde) {
    constexpr int n = 36;
    Punto p[n], q[n];
    for (int i = 0; i < n; ++i) {
      float a = tau * i / n, d = 1 + .034f * std::cos(a * 5 + y) + .018f * std::sin(a * 9 + x);
      float u = d * std::cos(a), v = d * std::sin(a);
      p[i] = {x + u * w, y + v * h, z};
      q[i] = {x + u * (w + 4), y + v * (h + 2.6f), z};
    }
    for (int i = 0; i < n; ++i) {
      int j = (i + 1) % n;
      tri({x, y, z}, p[i], p[j], centro, borde, borde);
      cara(p[i], p[j], q[j], q[i], borde, borde & 0xffffff);
    }
  }
  void nubes() {
    for (int i = -3; i < 9; ++i) {
      float x = i * 236.f + r(-45, 45), y = r(12, 117), z = 1950;
      vapor(x, y + 9, 128, 9, z, rgb(0xbfd9fc, 215), rgb(0xd0e6ff, 166));
      for (int j = 0; j < 5; ++j) {
        float a = x + (j - 2) * 39.f + r(-12, 12), h = r(21, 51) - 7 * std::abs(j - 2), w = r(33, 63);
        vapor(a, y + .5f * h - h * .77f, w, h * .75f, z, rgb(0xe4f0fe), rgb(0xb1cdf4, 220));
        vapor(a - 4, y - h * .62f, w * .96f, h * .65f, z, rgb(0xfffefa), rgb(0xf4faff, 230));
      }
      vapor(x + 127, y + 17, 74, 2, z, rgb(0xeaf7ff, 221), rgb(0xd5edff, 144));
    }
  }
  void farallon(float x, float y, float w, float h, float z) {
    // Meseta irregular con vetas verticales, grietas y cornisa cubierta de hierba.
    constexpr int n = 28;
    Punto p[n], q[n], u[n];
    for (int i = 0; i < n; ++i) {
      float a = tau * i / n, c = std::cos(a) * r(.94f, 1.05f), b = std::sin(a) * r(.83f, 1.13f);
      p[i] = {x + w * c, y + h * .26f * b + 9 * c, z - 26 * b};
      q[i] = {x + (w + 13) * c, y + h * (1 + .18f * b) + r(-5, 7), z - 32 * b};
      u[i] = {p[i].x + r(-7, 7), p[i].y + h * r(.31f, .68f), p[i].z};
    }
    for (int i = 0; i < n / 2; ++i) {
      int j = i + 1;
      float luz = std::clamp(.19f + .62f * i / (n / 2) + r(-.22f, .23f), 0.f, 1.f);
      auto k = mez(rgb(0x643e39), rgb(0xffcd86), luz), b = mez(k, rgb(0x4e573e), .42f);
      cara(p[i], p[j], u[j], u[i], mez(k, rgb(0x542a22), .33f), k);
      cara(u[i], u[j], q[j], q[i], k, b);
      tri(p[i], u[i], {p[i].x - 7, p[i].y, p[i].z}, rgb(0x502e29, 150));
      tri(u[i], q[i], {q[i].x + 6, q[i].y, q[i].z}, rgb(0x432627, 120));
      trazo(p[i], u[i], 1.2f, rgb(0x603e33));
      trazo(u[i], q[i], 1.25f, rgb(0x704739));
      trazo(u[i], u[j], 1.1f, rgb(0x804d35, 155));
      Punto a = p[i], d = p[j];
      a.y += r(4, 10);
      d.y += r(3, 8);
      cara(p[i], p[j], d, a, rgb(0x90b53c), rgb(0x416526));
      trazo(a, d, 1.6f, rgb(0x493926));
      disco(q[i].x, q[i].y, 24, r(3, 9), q[i].z, rgb(0x588238), rgb(0x6da841, 120));
    }
    for (int i = 0; i < n; ++i) {
      int j = (i + 1) % n;
      tri(p[i], p[j], {x, y, z}, rgb(0x93bd38), rgb(0xa6c747), rgb(0xc3de5c));
      trazo(p[i], p[j], 1.6f, rgb(0x738d32));
    }
    for (int i = 0; i < 60; ++i) {
      float a = r(0, tau), d = r(.13f, .85f), c = d * std::cos(a), b = d * std::sin(a);
      disco(x + w * c, y + h * .26f * b + 9 * c, r(3, 15), r(.7f, 2), z - 26 * b, rgb(0xf5eb7b, 155), rgb(0x6aad38, 78),
            6, .26f);
    }
  }

  void montes() {
    for (int i = 0; i < 5; i++) {
      float z = 1450 - i * 140.f;
      auto perfil = [&](float x) {
        return 132 + 28 * i + 23 * std::sin(x * .013f + 1.6f * i) + 12 * std::cos(x * .021f - i * 2.7f) +
               6 * std::sin(x * .044f) + 3 * std::sin(.095f * x + i);
      };
      Color claro = mez(rgb(0x9fcfa1), rgb(0x70b164), i * .25f), oscuro = mez(rgb(0x5c9e8d), rgb(0x275f4e), i * .25f);
      for (float x = -540; x < 1800; x += 10) {
        float a = perfil(x), b = perfil(x + 10);
        cara({x, a, z}, {x + 10, b, z}, {x + 10, 400, z}, {x, 400, z}, claro, oscuro);
      }
      for (int j = 0; j < 680; j++) {
        float x = r(-500, 1770), y = perfil(x) + r(4, 98), w = r(5, 42), h = r(3, 14);
        Color k = mez(oscuro, claro, .5f + .38f * std::sin(x * .04f + y * .068f) + r(-.19f, .19f));
        disco(x, y, w, h, z, k, mez(k, k & 0xffffff, .68f), 7, .3f);
      }
    }
  }

  void crater(float x, float y, float w, float h, float z) {
    const int n = 114;
    auto anillo = [&](int i, float radio, float hundir, float ruido) {
      float a = tau * i / n,
            d = radio * (1 + ruido * (.05f * std::sin(a * 7) + .035f * std::cos(a * 13) + r(-.04f, .04f)));
      const float c = std::sin(a);
      return Punto{x + w * d * std::cos(a), y + h * (d * c + hundir), z - 35 * d * c};
    };
    Punto borde[n], surco[n], fondo[n], exterior[n];
    for (int i = 0; i < n; ++i) {
      exterior[i] = anillo(i, 1.08f, .1f, .65f);
      borde[i] = anillo(i, 1, 0, .49f);
      surco[i] = anillo(i, r(.55f, .81f), .17f, .5f);
      fondo[i] = anillo(i, r(.07f, .29f), .47f, .55f);
    }
    for (int i = 0; i < n; ++i) {
      int j = (i + 1) % n;
      Color k = mez(rgb(0x302235), rgb(0xd0a976), r(.17f, .98f));
      cara(exterior[i], exterior[j], borde[j], borde[i], rgb(0x5c493a), k);
      cara(borde[i], borde[j], surco[j], surco[i], k, mez(k, rgb(0x35252a), .32f));
      cara(surco[i], surco[j], fondo[j], fondo[i], mez(k, rgb(0x35252a), .32f), rgb(0x594137));
      tri(fondo[i], fondo[j], {x, y + .47f * h, z}, rgb(0x594137));
      tri(borde[i], {borde[i].x + 3, borde[i].y + 1, borde[i].z}, surco[j], rgb(0x291e27, 150));
      trazo(borde[i], borde[j], 2, rgb(0x332333));
      trazo(exterior[i], exterior[j], 1.3f, rgb(0x4c3b2e));
      if (i % 3 == 0) {
        const auto& a = borde[i];
        const auto& b = fondo[j];
        Punto m{a.x * .6f + b.x * .4f + 5, a.y * .6f + b.y * .4f, z};
        tri(a, m, {m.x + 3, m.y + 2, z}, rgb(0xffce80, 130));
        trazo(m, {b.x + 11, b.y, z}, 1.6f, rgb(0x321f22, 151));
      }
    }
  }
  void torre(float x, float y, float w, float h, float z, int tipo) {
    const auto blanco = rgb(0xfff9df), sombra = rgb(0x6985a3), luz = rgb(0xc5e1ed), azul = rgb(0x365374);
    const auto techo = tipo % 3 == 0 ? rgb(0xe77358) : tipo % 3 == 1 ? rgb(0x62abc7) : rgb(0xedc361);
    disco(x + 5, y, w * 1.6f, w * .34f, z, rgb(0x345941, 170), rgb(0x345941, 40));
    if (tipo % 4 == 0) {
      disco(x, y - 2, w * 1.4f, w * .95f, z, luz, sombra, 18);
      disco(x - w * .36f, y - w * .39f, w * .79f, w * .54f, z, blanco, luz);
      rect(x - w * 1.3f, y - w * .43f, w * 2.6f, w * .23f, z, azul, azul);
      rect(x - w * .32f, y - w * .38f, w * .46f, w * .52f, z, techo, techo);
      return;
    }
    bool aguja = tipo % 5 == 1;
    float a = aguja ? w * .23f : w;
    rect(x - a * .5f, y - h, a, h, z, luz, sombra);
    rect(x - a * .4f, y - h, a * .5f, h, z, blanco, luz);
    if (aguja) {
      disco(x, y - h, w, w * .69f, z, blanco, sombra);
      for (int j = -1; j < 2; j++) rect(x - w * .86f, y - h + j * w * .2f, 1.72f * w, w * .084f, z, azul, sombra);
      rect(x - 1, y - h - w, 1.3f, w * .4f, z, azul, azul);
    } else {
      for (float f = y - h + 4; f < y - 2; f += 4.5f) {
        rect(x - .5f * w, f, w, 1.75f, z, azul, sombra);
        rect(x - w * .34f, f, w * .18f, 1.75f, z, luz, luz);
      }
      disco(x, y - h, w * .51f, w * .28f, z, blanco, techo);
      disco(x - w * .1f, y - h - w * .13f, w * .27f, w * .09f, z, blanco, blanco);
    }
  }
  void bloque(float x, float y, float w, float h, float z, bool roto = false) {
    const float l = x - w * .5f, b = x + w * .2f, d = x + w * .5f, a = y - h, m = w * .16f;
    Color azul = rgb(0x304665), luz = rgb(0xfff6d8), sombra = rgb(0x798795);
    if (roto) {
      luz = rgb(0xb9af92);
      sombra = rgb(0x595666);
    }
    cara({l, a, z}, {b, a + m, z}, {b, y, z}, {l, y - m, z}, luz, mez(luz, sombra, .45f));
    cara({b, a + m, z}, {d, a, z}, {d, y - m, z}, {b, y, z}, sombra, azul);
    for (float f = a + 4; f < y - m - 5; f += 6) {
      trazo({l + 2, f, z}, {b - 1, f + m * .83f, z}, 2.4f, azul);
      trazo({b + 1, f + m * .84f, z}, {d - 1, f, z}, 2.4f, rgb(0x253752));
      for (float j = 1; j < 4; ++j) {
        float u = j * .25f;
        rect(l + u * (b - l), f + u * m - 1, 1.3f, 3, z, luz, luz);
      }
    }
    cara({l, a, z}, {x - w * .25f, a - m, z}, {d, a, z}, {b, a + m, z}, luz, roto ? azul : rgb(0xc3e1ef));
    if (roto) {
      for (int i = 0; i < 6; ++i) {
        float p = l + w * i / 6, t = r(2, h * .33f);
        tri({p, a + 1, z}, {p + w * .11f, a - t, z}, {p + w * .23f, a + 3, z}, i % 2 ? azul : sombra);
        if (i % 2) trazo({p + 1, a, z}, {p + 2, a - t - 4, z}, 1.6f, azul);
      }
      tri({l, a, z}, {l + w * .31f, a + 3, z}, {l + w * .18f, a + h * .68f, z}, rgb(0x322c34));
      trazo({l + w * .17f, a + h * .6f, z}, {b, y - 4, z}, 1.4f, azul);
    } else {
      rect(x - 3, a - 4, 6, 5, z, rgb(0xfff2d5), sombra);
      trazo({x + 1, a - 4, z}, {x + 1, a - 12, z}, 1.6f, azul);
    }
  }
  void domo(float x, float y, float w, float z, Color oro) {
    auto azul = rgb(0x284363), luz = rgb(0xfff7ce);
    disco(x, y, w * 1.05f, w * .29f, z, azul, rgb(0x345941, 66), 24);
    disco(x, y - w * .28f, w, w * .69f, z, luz, rgb(0x647998), 26);
    disco(x - w * .18f, y - w * .51f, w * .77f, w * .47f, z, luz, oro, 26);
    disco(x - w * .43f, y - w * .74f, w * .25f, w * .09f, z, rgb(0xffffff), luz);
    rect(x - w, y - w * .38f, 2 * w, .26f * w, z, azul, rgb(0x6593b9));
    for (int i = -4; i < 5; ++i) rect(x + w * i * .207f, y - w * .38f, 1.9f, w * .27f, z, luz, luz);
    rect(x - .18f * w, y - w * .26f, w * .32f, w * .34f, z, azul, azul);
    rect(x - .14f * w, y - w * .21f, w * .22f, w * .31f, z, rgb(0x8bbae0), azul);
  }
  void barrio() {
    // De atrás hacia delante. Diferenciar el núcleo intacto y los bordes derruidos.
    for (int j = 0; j < 20; ++j) {
      float x = 648 + 16.f * j + r(-6, 6), y = 332 + r(-9, 6);
      if (j % 3)
        bloque(x, y, r(10, 22), r(26, 60), 561, j < 3 || j > 16);
      else
        torre(x, y, r(9, 21), r(36, 71), 555, 3);
    }
    bloque(687, 351, 26, 54, 520, true);
    bloque(712, 346, 26, 89, 520);
    torre(754, 344, 17, 93, 519, 6);
    torre(807, 338, 26, 62, 518, 2);
    bloque(839, 341, 24, 76, 515);
    domo(778, 341, 30, 513, rgb(0x81b9cb));
    bloque(660, 371, 22, 32, 490, true);
    torre(703, 374, 24, 49, 489, 2);
    domo(742, 367, 28, 488, rgb(0xeb9061));
    bloque(791, 377, 33, 65, 473);
    torre(835, 381, 18, 73, 472, 11);
    for (int j = 0; j < 12; ++j) {
      float x = 638 + j * 24.f, y = 394 + r(-7, 10);
      if (j % 3 == 0)
        bloque(x, y, 21, r(21, 46), 450, j < 5);
      else if (j % 3 == 1)
        torre(x, y, 19, r(29, 60), 440, 3);
      else
        domo(x, y, 18, 433, rgb(0xf1c248));
    }
    domo(695, 404, 21, 422, rgb(0x92c9dc));
    torre(746, 411, 21, 45, 416, 6);
    bloque(385, 326, 23, 41, 390, true);
    bloque(425, 343, 34, 32, 388, true);
    bloque(460, 358, 16, 24, 383, true);
    bloque(491, 393, 21, 33, 380, true);
  }

  void ciudad() {
    for (int j = 0; j < 5; j++) {
      float x = 220 + 190.f * j, y = 310 + 65 * std::sin(j * 3.86f);
      trazo({x - 480, y + 30, 550}, {x + 117, y - 19, 580}, 7, rgb(0xaeac94));
      trazo({x, y, 540}, {x - 105, y + 179, 370}, 9, rgb(0xaaa996));
    }
    crater(619, 274, 177, 42, 570);
    crater(567, 356, 106, 28, 490);
    for (int j = 0; j < 4; j++) {
      float x0 = std::array<float, 4>{390, 683, 96, 1080}[j];
      for (int i = 0; i < 42; i++) {
        float x = x0 + r(-58, 70), y = 311 + 34 * j + r(-19, 22), w = r(4, 18), h = r(6, 23), z = 480 - 26.f * j;
        tri({x - w, y, z}, {x - w * .2f, y - h, z}, {x + w, y, z}, rgb(0x52667a));
        tri({x - w, y, z}, {x - w * .2f, y - h, z}, {x + 2, y - h * .41f, z}, rgb(0xd9d8bd));
        trazo({x + 3, y - h, z}, {x + w, y, z}, 2, rgb(0x687b82));
      }
    }
    barrio();
    for (int j = 0; j < 16; j++)
      torre(190 + j * 19, 386 + 26 * std::cos(j * 1.29f), r(10, 25), r(21, 59), 392, int(azar() * 16));
    torre(352, 415, 24, 76, 385, 6);
    torre(411, 409, 23, 41, 385, 0);
    torre(719, 365, 19, 68, 385, 11);
  }

  void bosque() {
    for (int j = 0; j < 7; j++) {
      float z = 320 - 19.f * j;
      for (float x = -480; x < 1740; x += r(8, 19)) {
        float y = 444 + j * 22.f + 29 * std::cos(.006f * x) + r(-12, 10), w = r(8, 16) + j, h = r(31, 59) + j * 4;
        Color verde = mez(rgb(0x144639), rgb(0x37804b), azar()), sombra = rgb(0x0e3834);
        for (int i = 0; i < 4; i++) {
          float a = y - h + i * h * .17f, b = a + h * .48f, c = w * (.46f + .2f * i);
          tri({x, a, z}, {x - c, b, z}, {x + c, b, z}, verde, sombra, sombra);
          tri({x, a, z}, {x - c, b, z}, {x + 1, b - 5, z}, mez(verde, rgb(0x9eca52), .4f), verde, verde);
        }
      }
    }
  }
  void mata(float x, float y, float tam, float z, int n) {
    for (int i = 0; i < n; ++i) {
      float a = azar() * tau, rad = std::sqrt(azar()), u = rad * std::cos(a), b = rad * std::sin(a);
      float px = x + u * tam, py = y + b * tam * .81f, s = r(.075f, .23f) * tam;
      Color oscuro = mez(rgb(0x0c3636), rgb(0x1d6545), r(.1f, .9f));
      Color k = mez(oscuro, rgb(0x8dd566), std::clamp(.39f - b * .5f - u * .18f + r(-.23f, .23f), 0.f, .92f));
      disco(px, py, s, s * .86f, z, k, oscuro, 8, .27f);
      disco(px - .21f * s, py - .32f * s, s * .85f, s * .51f, z, k, k, 7, .35f);
    }
    for (int i = 0; i < n * 2; i++) {
      float a = azar() * tau, rad = std::sqrt(azar()), u = rad * std::cos(a), b = rad * std::sin(a);
      float px = x + u * tam, py = y + b * tam * .81f, s = r(.018f, .062f) * tam;
      Color k = mez(rgb(0x103631), rgb(0xa6e980), std::clamp(.54f - b * .55f - u * .27f + r(-.48f, .33f), 0.f, 1.f));
      disco(px, py, s, s * .85f, z, k, k, 5, .37f);
    }
  }
  void roca(float x, float y, float w, float h, float z, float caida) {
    constexpr int n = 15;
    Punto p[n], q[n];
    const Color linea = rgb(0x32232a), luz = rgb(0xe4c18b), sombra = rgb(0x795443);
    for (int i = 0; i < n; i++) {
      float a = i * tau / n, rad = r(.8f, 1.14f), s = std::sin(a), c = std::cos(a);
      p[i] = {x + w * rad * c, y + h * rad * s, z * (1 - .12f * s)};
      q[i] = {p[i].x + r(-.13f, .19f) * w, p[i].y + caida, p[i].z};
    }
    for (int i = 0; i < n / 2 + 1; i++) {
      int j = (i + 1) % n;
      Color k = mez(linea, sombra, r(.28f, 1.1f));
      cara(p[i], p[j], q[j], q[i], k, linea);
      tri(p[i], p[j], {q[i].x, q[i].y - r(2, 34), q[i].z}, mez(k, luz, r(.08f, .53f)));
      trazo(p[i], q[i], 1.7f, linea);
    }
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      Punto a = p[i], b = p[j], c{x - w * .11f, y - h * .09f, z};
      Color k = mez(sombra, luz, r(.53f, .93f));
      tri(a, b, c, k, k, luz);
      trazo(a, b, 1.8f, linea);
      Punto d{a.x * .63f + c.x * .37f, a.y * .63f + c.y * .37f, a.z};
      tri(a, {a.x + 5, a.y, a.z}, d, mez(sombra, luz, .15f));
      if (i % 3 == 1) {
        trazo(d, {d.x + r(-25, 22), d.y + r(-8, 9), a.z}, 1, sombra);
        tri(a, b, d, mez(sombra, luz, r(.3f, .6f)));
      }
    }
    for (int i = 0; i < 32; ++i) {
      const float a = r(0, tau), rad = r(.16f, .72f), u = x + w * rad * std::cos(a), v = y + h * rad * std::sin(a);
      Color mancha = azar() > .5f ? rgb(0xffe6aa, 63) : rgb(0x835336, 39);
      disco(u, v, r(.08f, .23f) * w, r(.06f, .2f) * h, z, mancha, mancha, 8, .35f);
    }
    for (int i = 0; i < 55; i++) {
      float a = r(0, tau), rad = r(.09f, .83f), u = x + w * rad * std::cos(a), v = y + h * rad * std::sin(a);
      tri({u, v, z}, {u + r(2, 21), v - r(.3f, 4), z}, {u + 1, v + 1, z}, rgb(0x644939, 117));
    }
  }
  void construir() {
    montes();
    cara({-500, 214, 780}, {1800, 214, 780}, {1800, 740, 213}, {-500, 740, 213}, rgb(0xb9d766, 0), rgb(0x519b39));
    rect(-500, 261, 2300, 432, 515, rgb(0x94c856), rgb(0x3c9851));
    for (int j = 0; j < 180; j++) {
      float x = r(-310, 1560);
      disco(x, 259 + 7 * std::sin(.025 * x), r(38, 97), r(5, 16), 550, rgb(0x9bc85a), rgb(0x91c75c), 13, .18f);
    }
    rect(-510, 25, 2320, 122, 711, rgb(0xbde5fa, 0), rgb(0xbde5fa, 59));
    rect(-510, 147, 2320, 167, 711, rgb(0xbde5fa, 59), rgb(0xd0edff, 0));
    ciudad();
    farallon(1356, 217, 208, 99, 553);
    farallon(1148, 255, 109, 66, 489);
    farallon(1391, 318, 165, 86, 425);
    farallon(1090, 369, 95, 53, 385);
    rect(-520, 140, 2320, 130, 369, rgb(0xb6dbf3, 0), rgb(0xb6dbf3, 37));
    rect(-520, 270, 2320, 178, 369, rgb(0xb6dbf3, 37), rgb(0xf8ebd4, 0));
    semilla = 92771;
    bosque();
    for (int i = 0; i < 11; i++) roca(-501 + 232 * i, 540 + 52 * std::cos(i * 6.92f), 180, 67, 120, 212);
    for (int i = 0; i < 8; i++) mata(-410 + i * 310, 587 + (i % 3) * 26, 132, 110, 93);
    roca(530, 583, 188, 66, 103, 166);
    roca(754, 503, 63, 113, 92, 238);
    roca(242, 649, 166, 63, 79, 115);
    roca(38, 671, 146, 101, 70, 115);
    trazo({324, 619, 69}, {314, 518, 69}, 13, rgb(0x422f28));
    trazo({320, 570, 69}, {278, 514, 69}, 7, rgb(0x513932));
    trazo({323, 583, 69}, {357, 513, 69}, 8, rgb(0x412d22));
    mata(347, 503, 91, 69, 219);
    mata(270, 604, 38, 64, 76);
    mata(357, 627, 41, 63, 74);
    mata(1158, 523, 106, 65, 123);
    mata(765, 608, 91, 62, 132);
    mata(607, 725, 93, 61, 128);
    roca(952, 683, 324, 153, 41, 290);
    roca(1343, 538, 126, 98, 36, 370);
    // Los últimos triángulos solo se pintan cuando se ve a Trunks.
    inicioSombra = v.size();
    disco(1013, 640, 156, 56, 40, rgb(0x422d2f, 160), rgb(0x352130, 24), 40, .07f);
    disco(933, 582, 62, 14, 40, rgb(0x231928, 199), rgb(0x342628, 77), 30, .12f);
    disco(1035, 701, 44, 16, 40, rgb(0x281a2c, 208), rgb(0x342628, 55), 30, .12f);
  }
};
// Letras que el menú principal ya dibuja. Se leen de la misma entrada AFS en US y en PAL.
// La hoja es de palabras, no de caracteres. Solo se toma la tinta de cada letra;
// el contorno debe unir las letras nuevas sin cortar el borde de la anterior.
struct Letras {
  struct Letra {
    char c;
    int x, y, w;
  };
  static constexpr Letra alfabeto[] = {
      {'r', 68, 18, 13},   {'a', 82, 18, 20},   {'o', 127, 18, 21}, {'n', 151, 18, 19},  {'i', 231, 18, 7},
      {'v', 239, 18, 19},  {'e', 259, 18, 20},  {'s', 296, 18, 18}, {'u', 71, 76, 18},   {'d', 115, 136, 18},
      {'m', 261, 136, 25}, {'t', 329, 136, 11}, {'P', 43, 196, 21}, {'c', 106, 196, 20}, {'S', 41, 255, 22},
      {'E', 124, 255, 21}, {'O', 41, 315, 27},  {'p', 71, 315, 20}, {'A', 182, 376, 26},
      {'g', 104, 18, 20},  {'l', 117, 76, 7},  {'T', 143, 136, 19}, {'k', 66, 255, 18}};
  struct Palabra {
    std::string texto;
    ps2::Tex textura;
  };
  using Hoja = ingame::native_ui::Image;
  Hoja hoja;
  std::array<Palabra, 6> cache;
  static Hoja leer() {
    constexpr chrome::Ficha atlas{false, 2033, 0, 512, 512, 0, 0, 512, 512, 0xb46715bfa4a3d142ull};
    const bool eu = settings::Region() == "eu";
    const auto root = HostDataRoot();
    if (root.empty()) return {};
    auto bytes = ingame::native_ui::LeerEntrada(root / (eu ? "eu" : "us") / chrome::Archivo(atlas, eu), atlas.entrada);
    const auto dds = chrome::Localizar(bytes, atlas);
    Hoja h;
    if (dds.empty() || !ingame::native_ui::DecodificarDds(dds, h) || h.w != atlas.w || h.h != atlas.h) return {};
    return h;
  }
  std::future<Hoja> lectura = std::async(std::launch::async, leer);

  // La 'R' se apoya en la P del menú, la 'C' en la O y la 'h' en la n. Los trazos
  // que faltan en la hoja mantienen el mismo grosor y los extremos redondeados.
  static int ancho(char c) {
    for (const auto& g : alfabeto)
      if (g.c == c) return g.w;
    switch (c) {
      case ' ':
        return 11;
      case 'f': return 14;
      case 'b': return 18;
      case 'q': return 20;
      case 'J': return 19;
      case 'Z':
      case 'V': return 23;
      case ',':
      case '.':
      case '!':
      case '\'': return 8;
      case 'C':
        return 26;
      case 'N':
      case 'R':
      case 'B':
        return 23;
      case 'h':
      case 'y':
        return 19;
      case 'x':
        return 18;
      case 'j':
        return 11;
      case 'w':
        return 26;
      default:
        return 0;
    }
  }
  float tinta(char c, float x, float y) const {
    auto trazo = [&](float ax, float ay, float bx, float by, float r = 3.1f) {
      float u = bx - ax, v = by - ay;
      float k = std::clamp(((x - ax) * u + (y - ay) * v) / std::max(.01f, u * u + v * v), 0.f, 1.f);
      return std::clamp(r + .5f - std::hypot(x - ax - k * u, y - ay - k * v), 0.f, 1.f);
    };
    float extra = 0;
    switch (c) {
      case ' ':
        return 0;
      case 'q': c = 'p'; x = 20 - x; break;
      case 'b': c = 'd'; x = 18 - x; break;
      case 'f':
        return std::max({trazo(5, 23, 5, 7), trazo(5, 7, 9, 3), trazo(9, 3, 12, 3), trazo(3, 11, 11, 11)});
      case 'V': return std::max(trazo(3, 3, 11, 23), trazo(11, 23, 20, 3));
      case 'J': return std::max({trazo(16, 3, 16, 18), trazo(16, 18, 12, 23), trazo(12, 23, 7, 23), trazo(7, 23, 3, 19)});
      case 'Z': return std::max({trazo(3, 3, 20, 3), trazo(20, 3, 3, 23), trazo(3, 23, 20, 23)});
      case '!': return std::max(trazo(4, 3, 4, 15), trazo(4, 23, 4, 23));
      case '.': return trazo(4, 23, 4, 23);
      case ',': return trazo(5, 23, 3, 28);
      case '\'': return trazo(4, 3, 4, 7);
      case 'N':
        return std::max({trazo(3, 3, 3, 23), trazo(3, 3, 20, 23), trazo(20, 3, 20, 23)});
      case 'R':
        c = 'P';
        extra = trazo(12, 14, 20, 23);
        break;
      case 'C':
        if (x > 14 && y > 8 && y < 18) return 0;
        c = 'O';
        break;
      case 'h':
        c = 'n';
        extra = trazo(3, 3, 3, 22);
        break;
      case 'j':
        return std::max({trazo(8, 3, 8, 3), trazo(8, 10, 8, 28), trazo(8, 28, 4, 30)});
      case 'x':
        return std::max(trazo(3, 10, 15, 23), trazo(15, 10, 3, 23));
      case 'w':
        return std::max({trazo(3, 10, 8, 23, 2.7f), trazo(8, 23, 13, 11, 2.7f), trazo(13, 11, 18, 23, 2.7f),
                         trazo(18, 23, 23, 10, 2.7f)});
      case 'y':
        return std::max(trazo(3, 10, 10, 23), trazo(16, 10, 7, 30));
      case 'B': {
        const float u = x - 13, v = y - (y < 13 ? 8 : 18);
        return std::max({trazo(3, 3, 3, 23), trazo(3, 3, 13, 3), trazo(3, 13, 13, 13), trazo(3, 23, 13, 23),
                         u < 0 ? 0.f : std::clamp(3.2f - std::abs(std::hypot(u * .8f, v) - 5), 0.f, 1.f)});
      }
    }
    for (const auto& g : alfabeto) {
      if (c != g.c) continue;
      auto muestra = [&](int i, int j) {
        if (i < 0 || i >= g.w || j < 0 || j >= 33) return 0.f;
        const auto* p = hoja.rgba.data() + 4 * ((g.y + j) * hoja.w + g.x + i);
        const float b = 236 - 62 * std::pow(std::min(1.f, j / 26.f), 1.5f);
        return std::clamp((int(p[2]) - int(p[0])) / b, 0.f, 1.f);
      };
      x -= .5f;
      y -= .5f;
      const int i = int(std::floor(x)), j = int(std::floor(y));
      return std::max(extra, std::lerp(std::lerp(muestra(i, j), muestra(i + 1, j), x - i),
                                       std::lerp(muestra(i, j + 1), muestra(i + 1, j + 1), x - i), y - j));
    }
    return 0;
  }
  // La ayuda usa la tinta de las letras del menú, sin el bisel ni el perfil de las opciones.
  Palabra pista;
  ps2::Tex rotular(const char* texto) const {
    struct Glifo { char c; int x, fila; bool acento, invertido; };
    std::vector<Glifo> letras;
    int anchos[4]{}, fila = 0;
    for (const char* p = texto; *p;) {
      const auto inicio = letras.size();
      int anchoPalabra = 0;
      while (*p && *p != ' ') {
        const bool acento = std::strncmp(p, "ú", 2) == 0, invertido = std::strncmp(p, "¡", 2) == 0;
        const char c = acento ? 'u' : invertido ? '!' : *p;
        if (!ancho(c)) return {};
        letras.push_back({c, anchoPalabra, fila, acento, invertido});
        anchoPalabra += ancho(c) + 2;
        p += acento || invertido ? 2 : 1;
      }
      while (*p == ' ') ++p;
      if (anchoPalabra > 490) return {};
      if (anchos[fila] && anchos[fila] + 13 + anchoPalabra > 490) {
        if (++fila == 4) return {};
      }
      if (anchos[fila]) anchos[fila] += 13;
      for (auto k = inicio; k < letras.size(); ++k) {
        letras[k].fila = fila;
        letras[k].x += anchos[fila];
      }
      anchos[fila] += anchoPalabra;
    }
    pasarela::Imagen im{584, 42 * (fila + 1), {}};
    im.rgba.resize(im.w * im.h * 4);
    for (auto g : letras) {
      const int ox = (im.w - anchos[g.fila]) / 2 + g.x, oy = 42 * g.fila + 7;
      for (int j = 0; j < 33; ++j)
        for (int i = 0; i < ancho(g.c); ++i) {
          const float x = i + .5f, y = g.invertido ? 25.5f - j : j + .5f;
          float v = tinta(g.c, x, y);
          if (v > 0) v = std::min({v, tinta(g.c, x - .8f, y), tinta(g.c, x + .8f, y),
                                    tinta(g.c, x, y - .8f), tinta(g.c, x, y + .8f)});
          if (g.acento && j < 6 && std::abs(i + j - 12) < 3) v = 1;
          auto* pixel = im.rgba.data() + 4 * ((oy + j) * im.w + ox + i);
          pixel[0] = pixel[1] = pixel[2] = 18;
          pixel[3] = uint8_t(255 * v);
        }
    }
    return ps2::Crear(im, false, false);
  }
  ps2::Tex componer(const std::string& texto, bool titulo) const {
    int w = 16;
    for (char c : texto) {
      if (!ancho(c)) return {};
      w += ancho(c) + 2;
    }
    // Dos muestras por píxel del atlas para suavizar los giros y el perfil.
    const int W = w * 2, H = 104;
    std::vector<float> distancia(W * H, 64.f);
    int ox = 8, i = 0;
    for (char c : texto) {
      const int n = ancho(c);
      const float giro = titulo ? .13f * std::sin(i * 2.8f - 1.1f) : 0;
      const float salto = titulo ? 1.9f * std::sin(i * 2.2f + .7f) : 0;
      for (int j = -5; j < 38; ++j)
        for (int k = -6; k < n * 2 + 6; ++k)
          for (int b = 0; b < 2; ++b) {
            float x = k * .5f + .25f, y = j + b * .5f + .25f - salto;
            const float v = tinta(c, x + (y - 13) * giro, y - (x - n * .5f) * giro);
            if (v <= .08f) continue;
            float& d = distancia[((j + 9) * 2 + b) * W + ox * 2 + k];
            d = std::min(d, .5f - v);
          }
      ox += n + 2;
      ++i;
    }
    for (int dir : {1, -1}) {
      for (int y = dir > 0 ? 1 : H - 2; y > 0 && y < H - 1; y += dir)
        for (int x = dir > 0 ? 1 : W - 2; x > 0 && x < W - 1; x += dir) {
          const int k = y * W + x, l = k - dir * W;
          distancia[k] = std::min({distancia[k], distancia[k - dir] + .5f, distancia[l] + .5f, distancia[l - 1] + .707f,
                                   distancia[l + 1] + .707f});
        }
    }
    pasarela::Imagen imagen{W, H, {}};
    imagen.rgba.resize(W * H * 4);
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        int k = y * W + x;
        float d = distancia[k], v = std::clamp((y - 18) / 52.f, 0.f, 1.f);
        Color color;
        if (titulo) {
          const float sombra = distancia[std::max(0, y - 4) * W + std::min(W - 1, x + 3)];
          color = mez(rgb(0x291707, 0), rgb(0x291707, 185), (5 - sombra) * .6f);
          color = mez(color, rgb(0x412405), 3.8f - d);
          color = mez(color, rgb(0x9a4506), 1.f - d);
          color = mez(color, mez(rgb(0xffde4d), rgb(0xc95b0c), v * v), .5f - d);
        } else {
          color = mez(rgb(0xd8dddb, 0), rgb(0xf1f1ec, 209), 5.2f - d);
          color = mez(color, rgb(0x020405), 3.1f - d);
          color = mez(color, mez(rgb(0x01d9ec), rgb(0x0e83ae), v * std::sqrt(v)), .5f - d);
        }
        std::memcpy(imagen.rgba.data() + k * 4, &color, 4);
      }
    return ps2::Crear(imagen, false, false);
  }
  bool pintar(ImDrawList* dl, int fila, const char* texto, ImVec2 q, float s, ImU32 tinte) {
    if (fila == 4 && lectura.valid() && lectura.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
      hoja = lectura.get();
    if (hoja.rgba.empty()) return false;
    auto& p = cache[fila];
    const bool titulo = fila >= 4;
    if (p.texto != texto) {
      p.texto = texto;
      p.textura = componer(texto, titulo);
    }
    if (!p.textura) return false;
    const float k = s * (titulo ? .94f : .66f);
    float x = q.x - (titulo ? .5f * p.textura.w : 16.f) * k, y = q.y - 44 * k;
    dl->AddImage(p.textura.id(), {x, y}, {x + p.textura.w * k, y + p.textura.h * k}, {}, {1, 1}, tinte);
    return true;
  }
};

namespace interfaz = dbz3::ingame::style;

// Las coordenadas de la interfaz del juego están referidas a 900 de alto.
// El valle usa su propia cámara y no se recorta al colocar la lista.
struct Rotulo {
  ImDrawList* dl;
  interfaz::Area a;
  ImVec2 p(float x, float y) const { return a.At(x, y); }

  Letras& letras() const {
    static Letras tipos;
    return tipos;
  }
  void nombre() const {
    if (const auto sc = interfaz::Img("pergamino")) interfaz::DrawPic(dl, sc, p(2, 17), p(607, 193), {4, 2, 452, 132});
    auto linea = [&](int id, float x, float y, const char* texto) {
      if (!letras().pintar(dl, id, texto, p(x, y), a.s, IM_COL32_WHITE)) interfaz::TitleText(dl, a, x, y, 335, texto);
    };
    linea(4, 245, 58, "Another");
    linea(5, 283, 118, "Road");
  }
  // Las etiquetas de esta pantalla no son palabras del atlas. Para los idiomas
  // que necesitan más glifos, dar la lista entera a la fuente localizada del juego.
  struct Textos {
    const char* idioma;
    std::array<const char*, 4> opciones, pistas;
    const char *sinDatos, *elegir, *volver;
  };
  static const Textos& textos() {
    static constexpr Textos idiomas[] = {
        {"es",
         {"Nueva historia", "Continuar", "Reiniciar personaje", "Extras"},
         {"¡Viaja al futuro con Trunks y defiende las ciudades de los ataques de Babidi!",
          "Continúa la historia desde tu última partida guardada.",
          "Restablece el tablero de un personaje y sus ranuras.",
          "Consulta tu progreso, tus rangos Z y las cartas que has conseguido."},
         "Sin partida guardada.",
         "Elegir",
         "Volver"},
        {"fr",
         {"Nouvelle histoire", "Continuer", "Réinitialiser", "Extras"},
         {"Rejoins Trunks dans le futur et protège les villes des attaques de Babidi !",
          "Reprends l'histoire depuis ta dernière sauvegarde.",
          "Réinitialise le plateau d'un personnage et ses emplacements.",
          "Consulte ta progression, tes rangs Z et les cartes obtenues."},
         "Aucune sauvegarde.",
         "Choisir",
         "Retour"},
        {"de",
         {"Neue Geschichte", "Fortsetzen", "Zurücksetzen", "Extras"},
         {"Reise mit Trunks in die Zukunft und schütze die Städte vor Babidis Angriffen!",
          "Setze die Geschichte beim letzten Spielstand fort.",
          "Setze das Kartenfeld eines Kämpfers und seine Plätze zurück.",
          "Sieh dir deinen Fortschritt, deine Z-Ränge und deine Karten an."},
         "Kein Spielstand vorhanden.",
         "Wählen",
         "Zurück"},
        {"it",
         {"Nuova storia", "Continua", "Azzera griglia", "Extra"},
         {"Viaggia nel futuro con Trunks e difendi le città dagli attacchi di Babidi!",
          "Riprendi la storia dall'ultimo salvataggio.", "Ripristina la griglia di un personaggio e i suoi slot.",
          "Controlla i progressi, i ranghi Z e le carte ottenute."},
         "Nessun salvataggio.",
         "Scegli",
         "Indietro"},
        {"pt",
         {"Nova história", "Continuar", "Zerar tabuleiro", "Extras"},
         {"Viaje para o futuro com Trunks e proteja as cidades dos ataques de Babidi!",
          "Continue a história a partir do último jogo salvo.", "Restaure o tabuleiro de um personagem e seus espaços.",
          "Veja seu progresso, suas classificações Z e as cartas que ganhou."},
         "Nenhum jogo salvo.",
         "Escolher",
         "Voltar"},
        {"ja",
         {"新しいストーリー", "つづきから", "キャラをリセット", "おまけ"},
         {"トランクスと未来へ行き、バビディの攻撃から街を守れ！", "セーブしたデータからストーリーを再開します。",
          "キャラクターのボードとスロットを初期状態に戻します。",
          "ストーリーの進行度、Zランク、手に入れたカードを確認します。"},
         "セーブデータがありません。",
         "決定",
         "戻る"},
        {"en",
         {"New Story", "Continue", "Reset Character", "Bonus"},
         {"Join Trunks in the future and defend the cities from Babidi's attacks!", "Resume your last saved story.",
          "Reset a character's board and its slots.", "Check your progress, Z ranks and the cards you've collected."},
         "No save data.",
         "Select",
         "Back"}};
    const std::string_view idioma = dbz3::i18n::LangCode();
    for (const auto& loc : idiomas)
      if (loc.idioma == idioma) return loc;
    return idiomas[6];
  }
  void ayudaCentrada(const char* texto, bool nativa) const {
    interfaz::Speech(dl, p(28, 649), p(786, 858), a.s, "", -1);
    const auto centro = p(407, 753.5f);
    auto& tipo = letras();
    if (nativa && *texto && !tipo.hoja.rgba.empty()) {
      auto& pista = tipo.pista;
      if (pista.texto != texto) {
        pista.texto = texto;
        pista.textura = tipo.rotular(texto);
      }
      if (const auto& im = pista.textura) {
        const float x = im.w * .55f * a.s, y = im.h * .55f * a.s;
        dl->AddImage(im.id(), {centro.x - x, centro.y - y}, {centro.x + x, centro.y + y});
        return;
      }
    }
    auto* f = launcher::ui::GetFonts().speech;
    if (!f) f = ImGui::GetFont();
    const char* fin = texto + std::strlen(texto);
    float tam = 49 * a.s;
    std::vector<std::pair<const char*, const char*>> lineas;
    for (;;) {
      lineas.clear();
      for (const char* i = texto; i < fin;) {
        const char* j = f->CalcWordWrapPosition(tam, i, fin, 630 * a.s);
        if (j <= i) return;
        lineas.emplace_back(i, j);
        i = j;
        while (i < fin && (*i == ' ' || *i == '\n')) ++i;
      }
      if (tam * lineas.size() <= 198 * a.s || tam < 20 * a.s) break;
      tam *= .94f;
    }
    float y = centro.y - tam * .5f * lineas.size();
    for (auto [i, j] : lineas) {
      const float x = centro.x - .5f * f->CalcTextSizeA(tam, FLT_MAX, 0, i, j).x;
      dl->AddText(f, tam, {x, y}, rgb(0x151515), i, j);
      y += tam;
    }
  }
  void opciones(const Interfaz& u, float t) const {
    const auto& loc = textos();
    const auto& filas = loc.opciones;
    constexpr float izquierda = 108, derecha = 636, paso = 82, primera = 286;
    interfaz::Frame(dl, p(izquierda - 8, primera - 49), p(derecha + 8, primera + paso * 3 + 49), a.s);
    const float meta = primera + paso * u.fila;
    static float y = meta;
    if (u.edad < .08f) y = meta;
    y += (meta - y) * std::min(1.f, ImGui::GetIO().DeltaTime * 22);
    interfaz::Highlight(dl, p(izquierda, y - 40), p(derecha, y + 40), t);
    bool atlas = true;
    float cuerpo = 55 * a.s;
    for (const char* texto : filas) {
      for (const char* c = texto; *c; ++c)
        if (!Letras::ancho(*c)) atlas = false;
      cuerpo = std::min(cuerpo, interfaz::MenuTextFitSize(55 * a.s, texto, 480 * a.s));
    }
    for (int i = 0; i < 4; ++i) {
      const float entrada = 1 - std::clamp((u.edad - .045f * i) / .22f, 0.f, 1.f);
      const float x = 130 - 24 * entrada * entrada, cy = primera + paso * i;
      const bool sel = i == u.fila, apagado = !u.guardado && (i == 1 || i == 2);
      const Color tinte = sel ? IM_COL32_WHITE : apagado ? rgb(0xa6a6a6, 176) : rgb(0x949494);
      if (!atlas || !letras().pintar(dl, i, filas[i], p(x, cy), a.s, tinte)) {
        auto* f = launcher::ui::GetFonts().menu;
        if (!f) f = ImGui::GetFont();
        ImVec2 q = p(x, cy);
        q.x += f->CalcTextSizeA(cuerpo, FLT_MAX, 0, filas[i]).x * .5f;
        interfaz::MenuTextB3(dl, q, cuerpo, filas[i], sel, apagado && !sel);
      }
    }
    const char* ayuda = u.aviso_s > 0                                 ? u.aviso.c_str()
                        : !u.guardado && (u.fila == 1 || u.fila == 2) ? loc.sinDatos
                                                                      : loc.pistas[u.fila];
    const std::string_view idioma = loc.idioma;
    ayudaCentrada(ayuda, idioma == "es" || idioma == "en");
    interfaz::HelpLine(dl, p(962, 823), (interfaz::JuegoIconos() == "keyboard" ? 36 : 43) * a.s,
                       {{"A", loc.elegir}, {"B", loc.volver}});
  }
};

// Luz y tela de la portada. El material solo toca el búfer RGBA de este fotograma.
// Los recursos de batalla y las texturas del juego permanecen intactos.
struct Acabado {
  float x = 0, y = 0;
  static int byte(float a) { return std::clamp(int(a + .5f), 0, 255); }
  // Pliegues por pierna sobre una máscara de iluminación. La costura, las sombras y el contorno nativos se conservan.
  static float tela(float x, float y) {
    // Barras de luz con dos aristas que convergen en una costura. Cada una tiene
    // una sombra a continuación y se apaga al llegar a la otra cara del pantalón.
    auto pliegue = [&](float ax, float ay, float bx, float by, float alto, float luz) {
      const float dx = bx - ax, dy = by - ay, d2 = dx * dx + dy * dy;
      float u = ((x - ax) * dx + (y - ay) * dy) / d2;
      if (u <= 0 || u >= 1) return 0.f;
      const float v = ((y - ay) * dx - (x - ax) * dy) / std::sqrt(d2);
      const float w = alto * 5.3f * u * (1-u) * (1-u);
      if (v < -w || v > 1.31f * w) return 0.f;
      return v <= 0 ? luz * std::min(1.f, w + v) * (.92f - u * .5f)
                    : -std::min(12.f, luz) * std::min(1.f, 1.31f * w - v);
    };
    float q = 0;
    if (x < 1203 || (x < 1224 && y > 570)) {
      q += pliegue(1158, 491, 1197, 537, 16, 34);
      q += pliegue(1146, 624, 1209, 579, 17, 29);
      q += pliegue(1148, 623, 1136, 576, 6, 26);
      q += pliegue(1140, 671, 1205, 635, 13, 39);
      q += pliegue(1144, 681, 1174, 690, 8, 21);
    } else {
      q += pliegue(1214, 447, 1248, 490, 11, 26);
      q += pliegue(1206, 535, 1293, 501, 13, 33);
      q += pliegue(1208, 541, 1266, 629, 22, 32);
      q += pliegue(1262, 627, 1304, 566, 8, 17);
      q += pliegue(1234, 653, 1272, 715, 14, 39);
      q += pliegue(1267, 710, 1326, 638, 11, 22);
      q += pliegue(1236, 724, 1272, 764, 10, 42);
      q += pliegue(1268, 761, 1342, 679, 12, 24);
    }
    return q;
  }
  void luz(pasarela::Imagen& rec) {
    const float s = 900.f / rec.h;
    // Las piezas dibujadas a mano acompañan al contorno de la cabeza durante la respiración.
    int cima = rec.h;
    for (int j = 0; j < rec.h / 4; ++j) {
      auto* p = rec.rgba.data() + size_t(j) * 4 * rec.w;
      for (int i = rec.w / 3; i < rec.w * 2 / 3; ++i) {
        auto* q = p + i * 4;
        if (q[3] > 160 && q[0] > 129 && q[2] > 129) {
          cima = j;
          break;
        }
      }
      if (cima != rec.h) break;
    }
    y = cima * s;
    float suma = 0;
    int filas = 0;
    for (int j = cima + int(77 / s); j < std::min(rec.h, cima + int(92 / s)); ++j) {
      const auto* p = rec.rgba.data() + size_t(j) * 4 * rec.w;
      int ini = rec.w, fin = 0;
      for (int i = 0; i < rec.w; ++i) {
        const auto* q = p + 4 * i;
        if (q[3] < 160 || q[2] < 100 || q[0] < 96 || q[0] > q[2] + 38) continue;
        ini = std::min(ini, i);
        fin = i;
      }
      if ((fin - ini) * s > 139 && (fin - ini) * s < 189) {
        suma += (ini + fin + 1 - rec.w) * .5f * s;
        ++filas;
      }
    }
    x = filas ? suma / filas + 14.2f : 0;
    const float dy = std::clamp(y - 70.f, -55.f, -39.f);
    for (int j = 0; j < rec.h; ++j) {
      auto* p = rec.rgba.data() + size_t(j) * 4 * rec.w;
      for (int i = 0; i < rec.w; ++i, p += 4) {
        if (p[3] < 65) continue;
        float u = (i - rec.w * .5f) * s - x, v = j * s - dy;
        int r = p[0], g = p[1], b = p[2];

        auto color = [&](float a, float c, float d) {
          p[0] = byte(a);
          p[1] = byte(c);
          p[2] = byte(d);
        };
        const bool neutral = std::max({r, g, b}) - std::min({r, g, b}) < 23;
        const bool brilla = r > 172 && g > 160 && b > 180;
        const bool chapa = (u - 106) * (u - 106) + 2.4f * (v - 375) * (v - 375) < 1490;
        const bool hebilla = std::abs(u + 55) < 17 && std::abs(v - 348) < 19;
        // La luz de contorno del combate es blanca. En la portada se mezcla con
        // el color local por material, incluidos los píxeles de los dos bajos.
        if (v > 354 && v < 400 && u > 68 && u < 146 && neutral && (u > 91 || v < 382) && (u < 132 || v > 367)) {
          // Corregir sólo la insignia que el codo comprime en esta pose.
          color(96, 72, 177);
        } else if (v > 431 && v < (u < -4 ? 714 : 815) && neutral && !(u > 106 && v < 510) &&
                   !(u > 31 && v < 493 && b > r + 6 && r > 126)) {
          float c = r < 85 ? (.38f * r - 5) : 27 + (.24f * (r - 85));
          c += tela(u + 1223, v) * std::clamp((r - 24.f) / 43, 0.f, 1.f);
          color(c, c + 1, c + std::min(7.f, r * .08f));
        } else if (brilla && v > 118 && v < 226 && u > 14) {
          const float reflejo = std::clamp((g-177.f)/68.f,0.f,1.f) * std::clamp((v-118.f)/53.f,0.f,1.f)
                                * std::clamp((u-14.f)/25.f,0.f,1.f);
          color(r-46*reflejo,g-77*reflejo,b-41*reflejo);
        } else if (brilla && v > 203 && v < 494 && !chapa && !hebilla &&
                   ((u < -58 && v > 238) || (u > 16 && v < 405) || (u > 27 && u < 122))) {
          float reflejo = std::clamp((g-160.f)/83.f,0.f,1.f);
          color(r+(144-r)*reflejo,g+(120-g)*reflejo,b+(209-b)*reflejo);
        } else if (v > 244 && v < 330 && u < -58 && g > b + 10 && r > g + 12 && r > 55 && r < 189) {
          color(.56f * r, 1.39f * r + 6, 1.51f * r + 14);
        } else if (v < 329 && r > g + 9 && g > b + 9 && u > -85 && u < 49) {
          // Un mismo tono de piel de la frente al pecho. Conservar la tinta del modelo.
          float l = std::clamp((r - 82.f) / 117.f, 0.f, 1.f);
          float k = std::clamp((u + 2 + .28f * (v - 196)) * .54f, 0.f, 1.f);
          const float bajo = std::clamp((v - 248 + .44f * (u + 39)) * .63f, 0.f, 1.f);
          k = std::max(k, bajo) * std::clamp((262 - v - .31f * u) * .35f, 0.f, 1.f);
          float d = std::clamp((g - 160.f) * .26f, -18.f, 14.f);
          color(r + l * (249 + .5f * d - 26 * k - r), g + l * (199 + d - 45 * k - g), b + l * (142 + d - 39 * k - b));
        } else if (v > 275 && v < 428 && u > -98 && u < 65 && g > b + 12 && r > g + 13 && r < 189 && r > 56 &&
                   std::abs(u + 70 - (v - 313) * .82f) < 27 && (v < 319 || v > 360 || u < -66 || u > -38)) {
          color(.56f * r, 1.39f * r + 6, 1.51f * r + 14);
        } else if (v > 399 && v < 520 && u > 107 && std::abs(r - g) < 18 && std::abs(g - b) < 18) {
          color(1.38f * r, .63f * r, .17f * r);
        } else if (v > 122 && v < 496 && b > r + 15 && b > g + 15 && r > g - 3) {
          color((r - 90) * 1.21f + 75, (g - 90) * 1.18f + 65, (b - 140) * 1.2f + 126);
        }
      }
    }
  }
  struct Trazo {
    ImDrawList* dl;
    float x, y, s;
    ImVec2 p(float u, float v) const { return {x + s * u, y + s * v}; }
    void linea(float a, float b, float c, float d, float w, Color k) const { dl->AddLine(p(a, b), p(c, d), k, s * w); }
    void plano(float a, float b, float c, float d, float e, float f, Color k) const {
      dl->AddTriangleFilled(p(a, b), p(c, d), p(e, f), k);
    }
    // Tinta fina, sin reflejos blancos en las puntas. Se desvanece hacia el extremo.
    void pelo(ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, float ancho) const {
      // De Casteljau: el trazo interior ocupa solo el nacimiento del mechón.
      auto mezcla = [](ImVec2 a, ImVec2 b, float f) { return ImVec2{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f}; };
      auto curva = [&](float f, float grosor, Color color) {
        ImVec2 ab = mezcla(a, b, f), bc = mezcla(b, c, f), cd = mezcla(c, d, f);
        ImVec2 u = mezcla(ab, bc, f), v = mezcla(bc, cd, f), fin = mezcla(u, v, f);
        dl->AddBezierCubic(p(a.x, a.y), p(ab.x, ab.y), p(u.x, u.y), p(fin.x, fin.y), color, s * grosor, 26);
      };
      curva(1, 1.05f, rgb(0x43273e, 195));
      curva(.88f, ancho * .89f, rgb(0x40233e, 228));
      curva(.59f, ancho * 1.35f, rgb(0x3d203e, 250));
      curva(.50f, ancho * .65f, rgb(0xbd8bbc, 228));
    }
  };

  void espada(ImDrawList* dl, ImVec2 origen, float s) const {
    // Guarda y vaina por detrás del hombro. La empuñadura es la del modelo.
    Trazo z{dl, origen.x, origen.y, s};
    auto p = [&](float x, float y) { return z.p(x, y); };
    const Color linea = rgb(0x1b1930), luz = rgb(0xc3ebee), metal = rgb(0x61899e);
    z.linea(1090, 215, 1158, 149, 10, linea);
    z.linea(1090, 215, 1158, 149, 6, metal);
    z.linea(1089, 214, 1157, 148, 2, luz);
    dl->AddCircleFilled(p(1090, 215), s * 7, linea, 12);
    dl->AddCircleFilled(p(1090, 215), s * 4.4f, luz, 12);
    z.plano(1102, 207, 1153, 156, 1172, 196, linea);
    z.plano(1110, 199, 1153, 162, 1170, 196, rgb(0xda6721));
    z.plano(1100, 211, 1147, 160, 1134, 185, metal);
    z.linea(1303, 360, 1412, 515, 50, linea);
    z.linea(1303, 360, 1412, 515, 45, rgb(0xb34614));
    z.linea(1306, 356, 1414, 508, 32, rgb(0xed7621));
    z.linea(1317, 352, 1423, 501, 5, rgb(0xffad48));
    auto forma = [&](std::initializer_list<ImVec2> puntos, Color c) {
      dl->AddConvexPolyFilled(puntos.begin(), int(puntos.size()), c);
    };
    forma({p(1378, 504), p(1410, 478), p(1423, 481), p(1437, 512), p(1440, 562), p(1403, 545), p(1384, 523)}, linea);
    forma({p(1381, 505), p(1412, 481), p(1421, 484), p(1434, 514), p(1437, 557), p(1406, 543), p(1387, 521)}, metal);
    forma({p(1410, 484), p(1420, 484), p(1434, 514), p(1437, 557), p(1426, 526)}, luz);
    z.linea(1392, 494, 1399, 505, 13, linea);
    z.linea(1390, 492, 1399, 504, 8, rgb(0xdd611c));
    z.linea(1419, 490, 1427, 512, 3, rgb(0xffffff));
  }
  void detalle(ImDrawList* dl, ImVec2 origen, float s, float t) const {
    const Color tinta = rgb(0x291e32), iris = rgb(0x1789bb), luz = rgb(0xfffefa), ceja = rgb(0x71496e);
    Trazo z{dl, origen.x, origen.y, s};
    auto p = [&](float x, float y) { return z.p(x, y); };
    auto forma = [&](std::initializer_list<ImVec2> puntos, Color c) {
      dl->AddConvexPolyFilled(puntos.begin(), int(puntos.size()), c);
    };
    z.x += std::clamp(x, -8.f, 8.f) * s;
    z.y += std::clamp(y - 24.f, -7.f, 7.f) * s;
    // Ojos y líneas de expresión. Se conserva la cara original bajo las líneas de tinta.
    z.plano(1171, 204, 1206, 187, 1200, 205, tinta);
    z.plano(1175, 203, 1203, 190, 1199, 203, luz);
    dl->AddEllipseFilled(p(1183, 199.4f), {4.8f * s, 4.6f * s}, tinta);
    dl->AddEllipseFilled(p(1183, 199.6f), {3.6f * s, 3.55f * s}, iris);
    dl->AddCircleFilled(p(1182, 199), 2.3f * s, tinta);
    dl->AddCircleFilled(p(1184.6f, 198.8f), 1.25f * s, luz);
    z.linea(1170, 204, 1206, 187, 3.2f, tinta);
    z.linea(1174, 200, 1206, 185, 2.1f, ceja);
    z.linea(1176, 205, 1201, 204, 1.55f, tinta);
    z.plano(1155, 193, 1166, 205, 1159, 205, tinta);
    z.plano(1157.5f, 198, 1164, 204, 1160, 204, luz);
    z.linea(1154.7f, 193, 1166, 204, 2.7f, tinta);
    z.linea(1159, 201, 1160, 204, 2.4f, iris);
    z.linea(1159.5f, 218, 1165, 221, 1.8f, rgb(0x69332a));
    z.linea(1166, 228, 1178, 228, 2.3f, rgb(0x432528));
    z.plano(1176, 227, 1184, 231, 1174, 229, rgb(0x512928));
    z.linea(1170, 234, 1175, 235, 1.4f, rgb(0x8c4c39));
    z.plano(1182, 212, 1198, 211, 1185, 216, rgb(0xffefd8, 170));
    z.linea(1175, 249, 1186, 249, 1.6f, rgb(0x392435));
    z.linea(1186, 249, 1220, 235, 1.6f, rgb(0x432534));
    float aire = std::sin(t * 2.35f) + .36f * std::sin(t * 4.1f);
    z.pelo({1163, 157}, {1153, 139}, {1147 + aire * 3, 98}, {1151 + aire * 4, 64}, 1.7f);
    z.pelo({1164, 157}, {1156, 128}, {1168 + aire * 3, 83}, {1186 + aire * 6, 59}, 1.5f);
    z.pelo({1274, 111}, {1286, 127}, {1298, 143 + aire * 2}, {1296 + aire * 3, 163 + aire * 4}, 1.35f);
    z.pelo({1164, 157}, {1154, 157}, {1141 + aire * 2, 183}, {1143 + aire * 4, 202}, 1.6f);
    z.pelo({1173, 153}, {1181, 165}, {1186, 178 + aire * 2}, {1186 + aire * 3, 193 + aire * 3}, 1.35f);
    z.x = origen.x;
    z.y = origen.y;
    // Parche en el plano exterior de la manga. Su aro sigue la perspectiva del brazo.
    const auto centro = p(1326, 371);
    auto aro = [&](float radio, Color color) {
      dl->AddEllipseFilled(centro, {.92f * radio * s, radio * s}, color, -.31f, 48);
    };
    Color negro = rgb(0x191529), blanco = rgb(0xfaf8ff);
    auto local = [&](float r, float a) {
      float u = .92f * r * std::cos(a), v = r * std::sin(a);
      return p(1326 + .95f * u + .305f * v, 371 - .305f * u + .95f * v);
    };
    auto arco = [&](float a, float b, float r, float w, Color color) {
      for (int i = 0; i <= 36; ++i) dl->PathLineTo(local(r, a + (b - a) * i / 36));
      dl->PathStroke(color, 0, w * s);
    };
    arco(.28f, 2.38f, 30, 13, negro);
    arco(.32f, 2.34f, 30, 9, rgb(0xb7b5cf));
    for (int i = 0; i < 14; i++) {
      float a = .44f + .126f * i;
      dl->AddLine(local(29, a), local(33, a), negro, 1.4f * s);
    }
    aro(28, negro);
    aro(24.8f, blanco);
    aro(19.8f, negro);
    arco(.43f, tau - .43f, 13.2f, 6.1f, blanco);
    dl->AddLine(local(7, -.43f), local(24, -.43f), negro, 3 * s);
    // Boca del bolsillo sobre los nudillos, por debajo del puño de la chaqueta.
    forma({p(1257, 460), p(1271, 472), p(1289, 485), p(1267, 480)}, rgb(0x080810));
    z.linea(1257, 462, 1266, 481, 4, rgb(0x464351));
    z.linea(1266, 481, 1294, 490, 3, rgb(0x3e3b46));
  }
};
struct Paisaje {
  Valle fondo, nube;
  ps2::Tex papel;
  Paisaje() {
    pasarela::Imagen im{256, 256, {}};
    for (int y = 0; y < 256; y++)
      for (int x = 0; x < 256; x++) {
        const int v = std::clamp(
            int(246 + fondo.r(-6, 6) + 2 * std::sin(y * .42 + x * .19) + 3 * std::cos(y * .15 - x * .08)), 224, 255);
        im.rgba.insert(im.rgba.end(), {(uint8_t)v, (uint8_t)v, (uint8_t)v, 255});
      }
    papel = ps2::Crear(im, false);
    fondo.construir();
    nube.nubes();
  }
};
bool Pintar(Interfaz& u, const ImGuiIO& io, ImDrawList* dl) {
  if (io.DisplaySize.x < 1.53f * io.DisplaySize.y) return false;
  static Paisaje mundo;
  u.figura_lista = vuelo_du::nativo::escena::PortadaDisponible() && vuelo_du::nativo::escena::PedirPortada();
  static int n = 0;
  if (std::getenv("DBZ3_TEST_AR_PORTADA") && !(n++ % 120))
    REXLOG_INFO("MENU34 UI {}x{} figura={} vertices={}", io.DisplaySize.x, io.DisplaySize.y, u.figura_lista,
                mundo.fondo.v.size());
  float s = io.DisplaySize.y / 720, t = float(ImGui::GetTime());
  ImVec2 centro{io.DisplaySize.x * .5f, io.DisplaySize.y * .5f};
  ImGui::GetBackgroundDrawList()->AddRectFilledMultiColor({0, 0}, io.DisplaySize, rgb(0x398ee4), rgb(0x398ee4),
                                                          rgb(0xdaffff), rgb(0xdaffff));
  mundo.nube.pintar(mundo.papel.id(), centro, s, t, 42 * std::sin(.085f * t));
  // El menú carece de una copia de profundidad. Se compone directamente el último
  // fotograma del motor sobre el terreno, sin volver a dibujar la malla de Trunks.
  static ps2::Tex capa;
  static Acabado acabado;
  static double ultimo = -1;
  if (u.figura_lista && ImGui::GetTime() - ultimo > .03) {
    ultimo = ImGui::GetTime();
    auto* rt = rex::Runtime::instance();
    auto* gs = rt ? rt->graphics_system() : nullptr;
    auto* pres = gs ? gs->presenter() : nullptr;
    rex::ui::RawImage im;
    if (pres && pres->CaptureGuestOutput(im) && im.width > 32 && im.height > 32 && im.stride >= 4 * im.width &&
        im.data.size() >= size_t(im.stride) * im.height) {
      int a = im.width * 56 / 100, b = im.width * 86 / 100;
      // El primer cuadro presentado todavía puede pertenecer al HUB.
      const auto* muestra = im.data.data() + im.stride * (im.height / 3) + 4 * a;
      if (muestra[1] > 180 && muestra[0] < 70 && muestra[2] < 70) {
        pasarela::Imagen rec{b - a, int(im.height), {}};
        rec.rgba.resize(size_t(rec.w) * rec.h * 4);
        for (int y = 0; y < rec.h; ++y) {
          auto* o = rec.rgba.data() + size_t(rec.w) * 4 * y;
          std::memcpy(o, im.data.data() + im.stride * y + 4 * a, 4 * rec.w);
          for (int x = 0; x < rec.w; x++, o += 4) {
            int d = int(o[1]) - std::max(o[0], o[2]);
            o[3] = x < 2 || x >= rec.w - 2 ? 0 : std::clamp(255 - d * 3, 0, 255);
            if (d > 0) o[1] -= d;
          }
        }
        acabado.luz(rec);
        if (std::getenv("DBZ3_TEST_AR_PORTADA") && !(n % 120))
          REXLOG_INFO("MENU34 toma {}x{} alto={} dx={}", rec.w, rec.h, acabado.y, acabado.x);
        capa = ps2::Crear(rec);
      }
    }
  }
  const bool conTrunks = capa && u.figura_lista;
  mundo.fondo.pintar(mundo.papel.id(), centro, s, t, 0, conTrunks);
  if (conTrunks) {
    const float k = s * .8f;
    const ImVec2 origen{centro.x - 800 * k, -46 * k};
    acabado.espada(dl, origen, k);
    dl->AddImage(capa.id(), {centro.x + 146.5f * s, 0}, {centro.x + 530.5f * s, 720 * s});
    acabado.detalle(dl, origen, k, t);
  }
  const float k = io.DisplaySize.y / 900;
  const float x = std::max(0.f, centro.x - 745 * k);
  Rotulo ui{dl, {{x, 0}, {x + 1200 * k, io.DisplaySize.y}, k}};
  ui.nombre();
  ui.opciones(u, t);
  return true;
}
}  // namespace dbz3::another_road::portada
