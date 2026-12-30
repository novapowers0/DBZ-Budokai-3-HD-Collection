// SPDX-License-Identifier: MIT
#include "mapa_render.h"
#include "anim_figura.h"
#include "trunks20.h"
#include "vuelo_b3.h"
#include "contorno_suave.h"
#include "puente_b3.h"
#include "../mods.h"
#include "../launcher/launcher_state.h"
#include <rex/logging.h>
#include <rex/ui/immediate_drawer.h>
#include <map>
#include <fstream>
#include <cstring>
#include "chrome_afs.h"
#include "estilo_b3.h"

#include "../ingame/native_ui.h"
#include "../ingame/hud_forma.h"
#include "../launcher/settings.h"
#include "../launcher/ui_kit.h"
#include "../region.h"
#include "../survivors/fx_catalogo_b3.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <execution>
#include <future>
#include <numeric>
#include <set>
#include <thread>
#include <rex/cvar.h>
#include <rex/logging.h>

#include "../heroe_tandas.h"
#include "../ingame/game_style.h"
#include "../ps2_modelo.h"

REXCVAR_DEFINE_BOOL(dbz3_ar_figuras_nativas, true, "DBZ3/Mods",
                    "Another Road: luz y brillo del combate de B3 en las figuras del mapa, y vuelo completo (reposo, "
                    "arranque, crucero, rápido, frenado y giro) en aliados y enemigos. OFF = dibujo anterior.");
// Mapas de campo abierto (mapa_sb2.inl): salen de medir otro juego y no van en el paquete publico.
// -DDBZ3_AR_MAPAS_SB2=OFF en CMake (o fuentes sin el .inl) los deja fuera: ni un dato en el exe.
#if !defined(DBZ3_SIN_MAPAS_SB2) && __has_include("mapa_sb2.inl")
#define DBZ3_MAPAS_SB2 1
REXCVAR_DEFINE_BOOL(dbz3_ar_mapas_sb2, true, "DBZ3/Mods",
                    "Another Road: mapas de vuelo de campo abierto, con costa, ríos y poblados pequeños, y radar con la "
                    "costa real. OFF = mapas anteriores.");
static bool MapasSb2() { return REXCVAR_GET(dbz3_ar_mapas_sb2); }
#else
#define DBZ3_MAPAS_SB2 0
static bool MapasSb2() { return false; }
#endif

namespace dbz3::pasarela::nave {
float AltoVueloAR(int b3, int forma);
int FidTrajeB3(int b3, int traje, int forma);
float AltoRelFiguraB3(int b3, int forma, int fid);
bool DibujarFiguraB3En(dbz3::ps2::Escena* esc, const dbz3::ps2::Camara& cam, int b3, int forma, dbz3::ps2::V3 suelo,
                       float alto, float giro, int clip, float t, int fid = -1, float dura = 0.f, float ciclo = -1.f,
                       int clip_prev = -1, float t_prev = 0.f, float mezcla = 0.f);
}  // namespace dbz3::pasarela::nave

namespace dbz3::ingame::style {
Imagen ImagenFondo(const ImGuiIO&);
}
namespace dbz3::another_road::render {
namespace {
namespace st = dbz3::ingame::style;
using P = ImVec2;
using C = ImU32;
using S = Sprite;
constexpr float tau = 6.2831853f;
constexpr C rgb(unsigned hex, int a = 255) {
  return IM_COL32((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, a);
}
constexpr C ink = rgb(0x07192e), paper = rgb(0xfff9e6), gold = rgb(0xffd24b), cyan = rgb(0x52eeff),
            green = rgb(0x76ff9a), red = rgb(0xff5151), orange = rgb(0xff9324), purple = rgb(0xdc82ff);
C fade(C c, float f) {
  return (c & ~IM_COL32_A_MASK) | (C(255 * std::clamp(f, 0.f, 1.f)) << IM_COL32_A_SHIFT);
}
float ratio(float x, float m) {
  return m > 0 ? std::clamp(x / m, 0.f, 1.f) : 0;
}
float phase(float t) {
  return t - std::floor(t);
}
P offset(P p, float x, float y) {
  return {p.x + x, p.y + y};
}
P radial(P p, float a, float r, float aspect = 1) {
  return offset(p, std::cos(a) * r, std::sin(a) * r * aspect);
}
struct Palette {
  C sky, haze, ground, light, shade;
};
constexpr Palette colors[] = {{rgb(0x2878ae), rgb(0xffedb5), rgb(0x669951), rgb(0x9dc75e), rgb(0x386f55)},
                              {rgb(0x326ea6), rgb(0xfdeac6), rgb(0x718e94), rgb(0xbcd2cb), rgb(0x405e72)},
                              {rgb(0xb95342), rgb(0xffd689), rgb(0xc87845), rgb(0xf6ae5b), rgb(0x813e37)},
                              {rgb(0x2564ae), rgb(0xadefee), rgb(0x166c99), rgb(0x36c8c0), rgb(0x104e78)},
                              {rgb(0x31a978), rgb(0xdfff90), rgb(0x489968), rgb(0x39a395), rgb(0x286269)},
                              {rgb(0x93599a), rgb(0xffeda0), rgb(0xe4a451), rgb(0xffeaad), rgb(0xb76151)},
                              {rgb(0x242157), rgb(0xb785dc), rgb(0x549642), rgb(0xa6d854), rgb(0x356145)}};

// Coordenadas de pantalla en unidades de Area. El terreno y los marcadores
// comparten el mismo plano cercano y la misma division por profundidad.
struct Point {
  P p;
  float k = 0;
  explicit operator bool() const { return k > 0; }
};

struct Camera {
  static constexpr float centroY = 515;
  float x, y, sn, cs, pitch, sp, cp, focal, distance, height;
  float horizonte() const { return centroY - focal * sp / cp; }
  explicit Camera(const MapaVista& v)
      // SimMapa rota el avance (0,-1) a (-sin(yaw),-cos(yaw)).
      : x(v.cam_x),
        y(v.cam_y),
        sn(-std::sin(v.cam_yaw)),
        cs(std::cos(v.cam_yaw)),
        pitch(std::clamp(v.cam_pitch, .31416f, .38397f)),
        sp(std::sin(pitch)),
        cp(std::cos(pitch)),
        focal(690 * std::clamp(v.zoom, .85f, 1.12f)),
        distance(v.cam_modo == 0   ? 176.f
                 : v.cam_modo == 1 ? 285.f
                                   : 355.f),
        height(91 + distance * sp) {}

  float forward(float wx, float wy) const { return (wx - x) * sn - (wy - y) * cs; }
  Point project(float wx, float wy, float h = 0) const {
    const float z = distance * cp + forward(wx, wy), down = height - h;
    const float depth = cp * z + sp * down;
    if (depth < 24) return {};
    const float k = focal / depth;
    return {{600 + ((wx - x) * cs + (wy - y) * sn) * k, centroY + (down * cp - z * sp) * k}, k};
  }
};

struct FiguraVuelo {
  const UnidadVista* u;
  Point q;
  float hh = 0, relativa = 0;
  bool vuelo = false;
};

struct ZonaVuelo {
  float x0, y0, x1, y1;
  bool cruza(ZonaVuelo b, float margen = 0) const {
    return x0 < b.x1 + margen && x1 + margen > b.x0 && y0 < b.y1 + margen && y1 + margen > b.y0;
  }
};

// Las fichas libres dejan sitio al marco de los duelos cuando aparece.
// Las mismas medidas se reservan al colocar marcadores del mundo.
struct FichaAliado {
  float x, y, w, h;
};
constexpr FichaAliado fichaAliado(float left, float right, float limite, float lista,
                                 int n, int i, bool duelos) {
  if (duelos) {
    const float paso = std::min(102.f, (588 - lista - 6) / n);
    return {left + 14, lista + 6 + paso * i, std::min(372.f, limite - left - 26), paso - 5};
  }
  const float ancho = std::min(426.f, (right - left - 24) / n - 14);
  const float x = left + 19 + (n > 1 ? (right - left - 38 - ancho) * i / (n - 1) : 0);
  return {x, 712, ancho, 100};
}

struct Canvas {
  ImDrawList* d;
  st::Area a;
  const MapaVista& v;
  float s, t, left, right;
  const UnidadVista* player;
  Camera cam;
  const EstadoCampo& campo;
  bool sprite(S clave, P p, float w, float h, C tint = IM_COL32_WHITE) const {
    return DrawAtlasSprite(d, clave, px(p), px(offset(p, w, h)), tint);
  }
  bool icon(S clave, P p, float r, C tint = IM_COL32_WHITE) const {
    return sprite(clave, offset(p, -r, -r), 2 * r, 2 * r, tint);
  }
  void tactico() const;
  ImTextureID cap{}, cliff{}, espuma{};
  std::string topografia() const {
    const int mapa = v.mapa_fisico >= 0 ? v.mapa_fisico : int(v.bioma);
    return "radar_topo_" + std::to_string(std::clamp(mapa, 0, 6));
  }
  P px(P p) const { return a.At(p.x, p.y); }
  bool onScreen(Point q, float pad = 0) const {
    return q && q.p.x >= left - pad && q.p.x <= right + pad && q.p.y >= -pad && q.p.y <= 900 + pad;
  }
  void gradient(P p, P q, C top, C bottom) const { d->AddRectFilledMultiColor(px(p), px(q), top, top, bottom, bottom); }
  void tri(P p, P q, P r, C c) const {
    if ((q.x - p.x) * (r.y - p.y) < (q.y - p.y) * (r.x - p.x)) std::swap(q, r);
    d->AddTriangleFilled(px(p), px(q), px(r), c);
  }
  void panel(P p, float w, float h, C rim, C fill, float cut = 10) const {
    auto layer = [&](float inset, C col) {
      const float x = p.x + inset, y = p.y + inset, r = p.x + w - inset, b = p.y + h - inset;
      const float k = std::min(cut, (b - y) * .5f);
      const P pts[] = {px({x + k, y}), px({r - k, y}), px({r, y + k}), px({r, b - k}),
                       px({r - k, b}), px({x + k, b}), px({x, b - k}), px({x, y + k})};
      d->AddConvexPolyFilled(pts, 8, col);
    };
    layer(0, ink);
    layer(2, rim);
    layer(5, fill);
    gradient(offset(p, cut + 3, 5), offset(p, w - cut - 3, h * .55f), fade(paper, .21f), fade(paper, 0));
    line(offset(p, cut + 2, 3), offset(p, w - cut - 2, 3), fade(paper, .7f), 1);
  }
  void line(P p, P q, C c, float w = 1.5f) const { d->AddLine(px(p), px(q), c, w * s); }
  void box(P p, P q, C c, float r = 0) const { d->AddRectFilled(px(p), px(q), c, r * s); }
  void dot(P p, float r, C c) const { d->AddCircleFilled(px(p), r * s, c, r > 100 ? 80 : r > 12 ? 24 : 10); }
  void oval(P p, float r, float h, C c, float stroke = 0) const {
    const int n = r > 100 ? 72 : 24;
    for (int i = 0; i < n; i++) d->PathLineTo(px(radial(p, tau * i / n, r, h)));
    if (stroke)
      d->PathStroke(c, ImDrawFlags_Closed, stroke * s);
    else
      d->PathFillConvex(c);
  }
  void label(P p, const std::string& str, float size, float width, C c = paper, float wrap = 0) const {
    if (str.empty() || width <= 0) return;
    if (!wrap && c == paper) {
      st::MenuTextB3(d, px(p), size * s, str.c_str(), false, false, width * s);
      return;
    }
    auto* f = dbz3::launcher::ui::GetFonts().menu ? dbz3::launcher::ui::GetFonts().menu : ImGui::GetFont();
    float fs = size * s;
    ImVec2 dim;
    for (int i = 0; i < 12; i++) {
      dim = f->CalcTextSizeA(fs, 1e7f, wrap ? width * s : 0, str.c_str());
      if (dim.x <= width * s && (!wrap || dim.y <= wrap * s)) break;
      fs *= std::min(.9f, width * s / dim.x);
    }
    P start = offset(px(p), -dim.x * .5f, -dim.y * .5f);
    for (int i = 0; i < 12; i++)
      d->AddText(f, fs, radial(start, tau * i / 12, fs * .075f), ink, str.c_str(), nullptr, wrap ? width * s : 0);
    d->AddText(f, fs, start, c, str.c_str(), nullptr, wrap ? width * s : 0);
  }
  void bar(P p, float w, float h, float f, C c, int parts = 1) const {
    box(offset(p, -1, -1), offset(p, w + 1, h + 1), ink, 2);
    box(p, offset(p, w, h), rgb(0x354459));
    if (f > 0) {
      box(p, offset(p, w * f, h), c);
      box(p, offset(p, w * f, h * .3f), fade(paper, .35f));
    }
    for (int i = 1; i < parts; i++) line(offset(p, w * i / parts, 0), offset(p, w * i / parts, h), ink, 1);
  }

  bool visible(const UnidadVista& u) const {
    if (u.bando < 2) return true;
    return v.mostrar_hud_enemigos &&
           (!u.oculta_radar || v.radar_pulso > .05f || std::hypot(u.x - v.jugador_x, u.y - v.jugador_y) <= 120);
  }
  void background(st::Imagen im) const;
  size_t terrain(size_t first) const;
  void land(P at, float r, float h, int seed, bool ciudad = false) const;
  void distrito(P at, int seed) const;
  void city(const CiudadVista& b) const;
  void ring(P at, float height, float radius, C color, float width) const;
  void ball(P p, int stars, float r) const;
  void portrait(P p, float r, const retratos::Retrato& cara, C color, const std::string& initials) const;
  void effect(P p, TipoFxVista type, float progress) const;
  float elevacionPiloto() const {
    if (!MapasSb2() || v.refuerzo >= 0) return 0;
    auto nivel = [](int c) { return c == 5 ? 7.f : c == 1 || c == 2 ? 3.f : 0.f; };
    const float u = std::clamp(v.tiempo_clip / (v.jugador_b3_clip == 3 ? .33f : .20f), 0.f, 1.f);
    return std::lerp(nivel(v.clip_anterior < 0 ? v.jugador_b3_clip : v.clip_anterior),
                     nivel(v.jugador_b3_clip), u * u * (3 - 2 * u));
  }
  P centroPiloto() const {
    const Point q = cam.project(v.jugador_x, v.jugador_y, 91);
    return {q ? std::clamp(q.p.x, 475.f, 725.f) : 600.f, 440 + 4 * std::sin(3 * t) - elevacionPiloto() * cam.focal / cam.distance};
  }
  ZonaVuelo zonaPiloto() const {
    const float x = centroPiloto().x;
    // Incluir los giros y las botas sin hacer oscilar las placas con la animación.
    return {x - 146, 268, x + 146, 632};
  }
  int aliadosLibres() const {
    int n = 0;
    for (const auto& u : v.unidades)
      if (u.bando == 1 && !u.en_combate && u.hp > 0) ++n;
    return std::min(3, n);
  }
  FichaAliado ficha(float lista, int n, int i) const {
    const float fin = std::min(zonaPiloto().x0, v.orden_rueda_abierta ? 375.f : right);
    return fichaAliado(left, right, fin, lista, n, i, !v.batallas_curso.empty());
  }
  ZonaVuelo zonaAviso() const {
    const auto piloto = zonaPiloto();
    const float x = left + 24, fin = right - 24;
    if (v.batallas_curso.empty()) return {x, 431, std::min(x + 488, piloto.x0 - 10), 557};
    return {std::max(fin - 488, piloto.x1 + 10), 431, fin, 557};
  }
  float alabeoPiloto() const {
    const float turn = std::remainder(v.jugador_giro - v.cam_yaw - tau * .5f, tau);
    return std::clamp(v.jugador_inclinacion - .43f * std::sin(turn), -.52f, .52f);
  }
  bool pilot() const;
  void anillos(bool frente) const;
  void estelaDespido(const FiguraVuelo& f) const;
  void llama() const;
  void auraCura(P c, float hh, float desfase) const;
  void onda(float f) const;
  std::vector<FiguraVuelo> models() const;
  void markers(const std::vector<FiguraVuelo>& figuras) const;
  void orderIcon(P icon, int i, C c) const;
  void hud() const;
  float yBuu() const { return v.tiempo_max > 0 ? 108.f : 20.f; }
  void clock() const;
  void minimap() const;
  void senzu(P p, bool enemy) const;
  void battles() const;
  void wheel() const;
};

void Canvas::ring(P at, float height, float radius, C color, float width) const {
  Point prev;
  for (int i = 0; i <= 64; ++i) {
    P q = radial(at, tau * i / 64, radius);
    Point next = cam.project(q.x, q.y, height);
    if (next && prev) line(prev.p, next.p, color, width);
    prev = next;
  }
}

// Taludes de seccion irregular. La base, la cornisa y la cubierta se
// proyectan por separado para conservar el paralaje al rodear una isla.
void Canvas::land(P at, float r, float h, int seed, bool ciudad) const {
  const int id = std::clamp(int(v.bioma), 0, 6);
  const auto& pal = colors[id];
  const Point center = cam.project(at.x, at.y, h);
  if (!center && id != 3) return;
  const float radius = center ? center.k * r : cam.focal;
  // A distancia, el estrato y la espuma se confunden con los anillos de objetivo.
  const bool distant = radius < 52 || (radius < 78 && right - left > 1800);
  const int count = distant ? 8 : radius > 85 ? 24 : 12;
  const bool water = id == 3 || id == 4;
  const float marea = water ? .027f * std::sin(v.reloj_anim * 2.4f + seed) : 0.f;
  const float talud = id == 2 ? 1.12f + .035f * (seed % 4) : id == 4 ? 1.09f : 1.15f;
  const float giro = water ? (seed % 17) * (tau / 17.f) : 0.f;
  const float cosGiro = std::cos(giro), sinGiro = std::sin(giro);
  // La extensión del terreno decorativo no identifica los puertos.
  const bool poblado = id == 3 && ciudad;
  const float largo = poblado ? .86f : id == 3 ? .56f + .09f * (seed % 5) : .77f + .04f * (seed % 4);
  struct Edge {
    Point foot, ledge, lip, rim, shore;
    P uv, dir;
  };
  auto edge = [&](int i) {
    const float angle = tau * (i % count) / count;
    const float f = id == 6 ? 1.f : .88f + .085f * std::sin(angle * 3 + seed) + .035f * std::cos(angle * 7);
    // Variar la silueta en coordenadas del mundo. El radio de la costa
    // sigue acotado por RadioIsla incluso al cambiar de nivel de detalle.
    P dir = radial({}, angle, f, .83f);
    if (water) {
      const float perfil = poblado ? .91f + .09f * std::cos(3 * angle + giro)
                           : id == 3 ? .79f + .12f * std::cos(3 * angle + giro) +
                                           .06f * std::sin(5 * angle + seed) + .03f * std::cos(8 * angle)
                                     : .94f + .06f * std::cos(4 * angle + giro);
      const P local = radial({}, angle, perfil, largo);
      dir = {local.x * cosGiro - local.y * sinGiro, local.y * cosGiro + local.x * sinGiro};
    }
    auto point = [&](float scale, float height) {
      return cam.project(at.x + r * scale * dir.x, at.y + r * scale * dir.y, height);
    };
    return Edge{point(talud, 0), point(talud - .02f, h * .48f), point(1.015f, h * .52f),
                point(1, h),     point(talud + .12f + marea, 0),        {.5f + .49f * dir.x, .5f + .49f * dir.y}, dir};
  };
  Edge rim[25];
  for (int i = 0; i <= count; ++i) rim[i] = edge(i);
  // Una pasada por material e isla. La espuma queda a ras de agua, el
  // corte conserva toda su altura y la cubierta tapa la pared posterior.
  auto pared = [&](int i) {
    const auto &l = rim[i], &q = rim[i + 1];
    if (!l.rim || !q.rim || !l.foot || !q.foot) return false;
    if (!center) return true;
    const float dx = q.rim.p.x - l.rim.p.x, dy = q.rim.p.y - l.rim.p.y;
    return dx * (center.p.y - l.rim.p.y) > dy * (center.p.x - l.rim.p.x);
  };
  if (water && !distant) {
    for (int i = 0; i < count; ++i) {
      const auto &l = rim[i], &q = rim[i + 1];
      if (!pared(i) || !l.shore || !q.shore) continue;
      const float u = (i % 4) * .25f;
      if (espuma)
        d->AddImageQuad(espuma, px(l.foot.p), px(q.foot.p), px(q.shore.p), px(l.shore.p),
                        {u, 0}, {u + .25f, 0}, {u + .25f, 1}, {u, 1}, fade(paper, .85f));
      else
        line(l.shore.p, q.shore.p, fade(paper, .65f), std::clamp(center.k, 1.f, 3.f));
    }
  }
  for (int i = 0; i < count; ++i) {
    if (!pared(i)) continue;
    const auto &l = rim[i], &q = rim[i + 1];
    if (!l.ledge || !q.ledge || !l.lip || !q.lip) continue;
    const float dy = q.rim.p.y - l.rim.p.y;
    auto band = [&](Point a0, Point a1, Point b0, Point b1, C light) {
      float u = (i % 4) * .25f;
      if (cliff)
        d->AddImageQuad(cliff, px(a0.p), px(a1.p), px(b1.p), px(b0.p), {u, 0}, {u + .25f, 0}, {u + .25f, 1}, {u, 1},
                        light);
      else
        d->AddQuadFilled(px(a1.p), px(a0.p), px(b0.p), px(b1.p), water ? rgb(0xb77a43) : pal.shade);
    };
    if (water) {
      band(l.rim, q.rim, l.foot, q.foot, l.uv.y > q.uv.y ? IM_COL32_WHITE : rgb(0xdac6be));
      continue;
    }
    if (distant) {
      band(l.rim, q.rim, l.foot, q.foot, rgb(0xc3baba));
      continue;
    }
    band(l.ledge, q.ledge, l.foot, q.foot, dy > 0 ? rgb(0x998ba0) : rgb(0x645879));
    d->AddQuadFilled(px(l.lip.p), px(q.lip.p), px(q.ledge.p), px(l.ledge.p), dy > 0 ? rgb(0xe4c38b) : rgb(0xb79269));
    band(l.rim, q.rim, l.lip, q.lip, dy > 0 ? IM_COL32_WHITE : rgb(0xd0c8ce));
    line(l.ledge.p, q.ledge.p, fade(ink, .69f), std::clamp(center.k, 1.5f, 4.f));
  }
  for (int i = 0; i < count; ++i) {
    const auto &l = rim[i], &q = rim[i + 1];
    if (id == 3 && (!center || !l.rim || !q.rim)) {
      // En un sobrevuelo bajo el centro puede estar detrás del ojo y
      // la punta de la isla seguir en pantalla. Cortar conservando sus UV.
      const P dir[] = {{}, l.dir, q.dir};
      auto mundo = [&](P v) { return offset(at, r * v.x, r * v.y); };
      auto profundidad = [&](P v) {
        const P p = mundo(v);
        return cam.cp * (cam.distance * cam.cp + cam.forward(p.x, p.y)) + cam.sp * (cam.height - h);
      };
      P pos[4], uv[4];
      int n = 0;
      auto guardar = [&](P v) {
        const P p = mundo(v);
        pos[n] = px(cam.project(p.x, p.y, h).p);
        uv[n++] = {.5f + .49f * v.x, .5f + .49f * v.y};
      };
      for (int j = 0; j < 3; ++j) {
        const P a = dir[j], b = dir[(j + 1) % 3];
        const float u = profundidad(a) - 25, v = profundidad(b) - 25;
        if (u >= 0) guardar(a);
        if ((u >= 0) != (v >= 0)) guardar(offset(a, (b.x - a.x) * u / (u - v), (b.y - a.y) * u / (u - v)));
      }
      if (n >= 3) {
        if (cap)
          d->AddImageQuad(cap, pos[0], pos[1], pos[2], pos[n - 1], uv[0], uv[1], uv[2], uv[n - 1], rgb(0xe2edac));
        else
          d->AddConvexPolyFilled(pos, n, rgb(0x82ad37));
      }
      continue;
    }
    if (!l.rim || !q.rim) continue;
    if (cap)
      d->AddImageQuad(cap, px(center.p), px(l.rim.p), px(q.rim.p), px(center.p), {.5f, .5f}, l.uv, q.uv, {.5f, .5f},
                      water ? rgb(0xe2edac) : IM_COL32_WHITE);
    else
      tri(center.p, l.rim.p, q.rim.p, water ? rgb(0x82ad37) : pal.light);
    if (!distant && !water) line(l.rim.p, q.rim.p, pal.light, std::clamp(1.6f * center.k, 1.f, 4.f));
  }
}

#include "mapa_tierra.inl"
#include "mapa_cielo.inc"
#if DBZ3_MAPAS_SB2
#include "mapa_sb2.inl"
#else
// Sin campo abierto activo() es siempre falso y quedan los mapas anteriores; el resto no se llega a ejecutar.
namespace sb2 {
constexpr float alcanceRadar = 1;
enum Dibujo { kAtlas };
struct Dato { int mapa = 0; float alcance = 1; };
constexpr bool activo(const Canvas&) { return false; }
inline C mar(const Canvas&) { return {}; }
inline ImTextureID agua(const Canvas&) { return {}; }
inline ImTextureID radar(const Canvas&) { return {}; }
inline Dato mundo(const Canvas&) { return {}; }
inline Dato plano(int) { return {}; }
inline P enRadar(float, P d) { return d; }
inline P deRadar(float, P q) { return q; }
inline void cielo(const Canvas&, float) {}
inline size_t terreno(const Canvas&) { return 0; }
inline void poblado(const Canvas&, const CiudadVista&) {}
inline void pixeles(Dibujo) {}
}  // namespace sb2
#endif

void Canvas::background(st::Imagen im) const {
  using B = BiomaMapa;
  const B b = v.bioma;
  const auto& pal = colors[std::clamp(int(b), 0, 6)];
  const float horizon = cam.horizonte();
  const float top = (im.p0.y - a.p0.y) / s;
  d->AddRectFilledMultiColor(px({left, horizon}), im.p1, pal.haze, pal.haze, pal.ground, pal.ground);
  gradient({left, horizon + 6}, {right, horizon + 180}, fade(pal.ground, 0), pal.ground);
  box({left, horizon + 180}, {right, (im.p1.y - a.p0.y) / s}, pal.ground);
  if (sb2::activo(*this)) box({left, horizon}, {right, (im.p1.y - a.p0.y) / s}, sb2::mar(*this));

  // Baldosas en el plano del mundo. Recortar en profundidad antes de proyectar.
  // La malla continental ya incluye el suelo y los cauces.
  const bool abierto = sb2::activo(*this);
  const bool continente = !abierto && tierra::continente(b);
  const auto suelo = abierto ? sb2::agua(*this) : continente ? ImTextureID{} : TexturaAR("fondo_" + std::to_string(std::clamp(int(b), 0, 6)));
  if (suelo) {
    estilo_b3::UI pincel{d, a.p0, s};
    // Las UV de ImGui son afines. Subdividir el agua manteniendo su escala
    // en el mundo reduce la deformación de las olas cerca de la cámara.
    const bool mar = abierto || b == B::Archipielago || b == B::NamekVerde;
    const int div = mar ? 4 : 1;
    const float lado = 175.f / div;
    struct Vertice {
      float x, z, u, v;
    };
    auto profundidad = [&](Vertice q) {
      return cam.cp * (cam.distance * cam.cp + cam.forward(q.x, q.z)) + cam.sp * cam.height;
    };
    const float x0 = std::floor(cam.x / 175) * 175, z0 = std::floor(cam.y / 175) * 175;
    // En el mar todas las teselas comparten material y altura. La profundidad
    // del vértice más lejano decide si se ve algo sobre el borde inferior.
    const float bajo = ((im.p1.y - a.p0.y) / s - Camera::centroY) / cam.focal;
    const float limite = cam.height / (cam.sp + bajo * cam.cp);
    const float avance = lado * cam.cp * (std::max(0.f, cam.sn) + std::max(0.f, -cam.cs));
    d->PushTexture(suelo);
    for (int iz = -12 * div; iz < 13 * div; ++iz)
      for (int ix = -12 * div; ix < 13 * div; ++ix) {
        const float x = x0 + ix * lado, z = z0 + iz * lado;
        if (mar) {
          const float f = profundidad({x, z, 0, 0});
          const float lateral = std::abs((x - cam.x) * cam.cs + (z - cam.y) * cam.sn);
          if (f + avance < limite - 1 || f > 2000 ||
              lateral > (f + 2 * lado) * std::max(600 - left, right - 600) / cam.focal + 2 * lado) continue;
        }
        const float u = (ix + 12 * div) % div / float(div), v0 = (iz + 12 * div) % div / float(div);
        const float du = 1.f / div;
        Vertice tile[] = {{x, z, u, v0}, {x + lado, z, u + du, v0},
                          {x + lado, z + lado, u + du, v0 + du}, {x, z + lado, u, v0 + du}};
        // El agua visible queda por delante del plano cercano. Enviar el
        // cuadrilátero entero sin reconstruir el polígono en cada subdivisión.
        if (mar && profundidad(tile[0]) > 25 + 2 * lado) {
          const float alpha = std::clamp((2000.f - profundidad(tile[0])) / 600.f, 0.f, .85f);
          auto punto = [&](int k) { return px(cam.project(tile[k].x, tile[k].z).p); };
          d->AddImageQuad(suelo, punto(0), punto(1), punto(2), punto(3), {u, v0}, {u + du, v0},
                          {u + du, v0 + du}, {u, v0 + du}, fade(IM_COL32_WHITE, alpha));
          continue;
        }
        Vertice rec[6];
        int n = 0;
        for (int i = 0; i < 4; i++) {
          auto q = tile[i], r = tile[(i + 1) % 4];
          float f = profundidad(q) - 25, g = profundidad(r) - 25;
          if (f >= 0) rec[n++] = q;
          if ((f >= 0) != (g >= 0)) {
            float k = f / (f - g);
            rec[n++] = {q.x + k * (r.x - q.x), q.z + k * (r.z - q.z), q.u + k * (r.u - q.u), q.v + k * (r.v - q.v)};
          }
        }
        if (n < 3) continue;
        float alpha = std::clamp((2000.f - profundidad(tile[0])) / 600.f, 0.f, .85f);
        if (alpha <= 0) continue;
        for (int j = 1; j + 1 < n; j += 2) {
          ImVec2 xy[4], uv[4];
          for (int k = 0; k < 4; k++) {
            auto q = rec[k == 0 ? 0 : std::min(n - 1, j + k - 1)];
            xy[k] = px(cam.project(q.x, q.z).p);
            uv[k] = {q.u, q.v};
          }
          pincel.material({}, suelo, xy, uv, fade(IM_COL32_WHITE, alpha));
        }
      }
    d->PopTexture();
  }

  if (abierto) {
    sb2::cielo(*this, top);
    // Conservar la paleta SB2 y proyectar las nubes del mapa en rumbos fijos.
    const cielo::Firmamento cieloMapa{*this};
    for (int i = 0; i < 10; ++i) {
      const float a = i * (tau / 10) + .16f * std::sin(4.3f * i) - .205f;
      cieloMapa.nube(a, .081f + .104f * phase(i * .3702f), .22f + .12f * phase(i * .442f),
                     .048f + .043f * phase(i * .716f), i);
    }
    return;
  }
  if (b == B::Archipielago) {
    gradient({left, horizon}, {right, 900}, rgb(0x97ceff, 162), rgb(0x296ad0, 77));
  }
  if (b == B::NamekVerde) {
    // Conservar los reflejos en el plano del mar sin competir con los cantiles.
    gradient({left, horizon}, {right, horizon + 185}, rgb(0xdaef83, 190), rgb(0x85bd67, 133));
    gradient({left, horizon + 185}, {right, 900}, rgb(0x85bd67, 133), rgb(0x1d746b, 142));
  }

  cielo::Firmamento{*this}.pintar(top);
  if (continente) return;  // Las vías terrestres forman parte de la malla.
  if (b == B::MetropoliOeste || b == B::MundoKaio) {
    const bool metro = b == B::MetropoliOeste;
    for (int road = metro ? -6 : 0; road <= (metro ? 6 : 0); ++road) {
      for (int axis = 0; axis < (metro ? 2 : 1); ++axis) {
        Point last;
        const bool circuit = b == B::MundoKaio;
        const int steps = circuit ? 90 : 42;
        for (int j = -steps; j <= steps; ++j) {
          const float along = std::floor((axis ? cam.y : cam.x) / 64) * 64 + j * 64;
          const float cross =
              metro ? (std::floor((axis ? cam.x : cam.y) / 220) + road) * 220 : 163 * std::sin(along * .005f);
          const P at = circuit ? radial({0, 0}, tau * .5f * j / steps, .32f * std::min(v.ancho, v.alto))
                               : P{axis ? cross : along, axis ? along : cross};
          const Point p = cam.project(at.x, at.y);
          if (last && p && (onScreen(p, 100) || onScreen(last, 100))) {
            const float w = 12 * (p.k + last.k);
            line(last.p, p.p, metro ? pal.shade : rgb(0xdfb774), w);
            line(last.p, p.p, metro ? paper : rgb(0xffda86), w * .07f);
          }
          last = p;
        }
      }
    }
  }
}

// Edificios de fondo. Los centros y las alturas se proyectan en mundo. Los
// perfiles de revolución mantienen su silueta al girar y no precisan mallas.
void Canvas::distrito(P at, int seed) const {
  const int tipo = seed % 9;
  if (tipo == 0) return;  // jardín entre manzanas
  const bool cupula = tipo <= 3, mirador = tipo == 4;
  const float radio = cupula ? 38.f : mirador ? 26.f : 19.f + seed % 12;
  const float alto = cupula ? 26.f + seed % 13 : mirador ? 84.f : 37.f + seed % 43;
  at = offset(at, float(seed % 37 - 18), float(seed % 31 - 15));
  const Point pie = cam.project(at.x, at.y, 0), cima = cam.project(at.x, at.y, alto);
  if (!pie || !cima || (!onScreen(cima, radio * cima.k + 8) && !onScreen(pie, radio * pie.k + 8))) return;
  const float r = radio * pie.k;
  const bool cerca = r > 20;
  const C cristal = campo.oscuro ? gold : rgb(0x216181);
  const C techo = seed % 5 == 0 ? rgb(0xffad48) : seed % 3 == 0 ? rgb(0x76d9e8) : paper;
  // Interpolar entre los dos extremos ya proyectados, incluida la fuga lateral.
  auto punto = [&](float x, float y) {
    return P{std::lerp(pie.p.x, cima.p.x, y) + x * radio * std::lerp(pie.k, cima.k, y),
             std::lerp(pie.p.y, cima.p.y, y)};
  };
  auto tramo = [&](float y, float z, float abajo, float arriba, C color) {
    d->AddQuadFilled(px(punto(-arriba, z)), px(punto(arriba, z)), px(punto(abajo, y)), px(punto(-abajo, y)), color);
  };
  const float ancho = mirador ? .28f : 1.f;
  const float hombro = cupula ? .35f : mirador ? .68f : .89f;
  if (cerca) {
    // Sombra de contacto corta para anclar los edificios al suelo texturado.
    const P sombra[] = {px(punto(-ancho, 0)), px(punto(-.6f * ancho, .09f)), px(punto(1.22f, .09f)),
                        px(punto(1.38f, 0)), px(punto(.79f, -.065f)), px(punto(-.6f * ancho, -.065f))};
    d->AddConvexPolyFilled(sombra, 6, fade(ink, .36f));
  }
  tramo(0, hombro, ancho, ancho, rgb(0x7797a7));
  if (cerca)
    d->AddQuadFilled(px(punto(-ancho, hombro)), px(punto(.38f * ancho, hombro)),
                     px(punto(.38f * ancho, 0)), px(punto(-ancho, 0)), paper);
  if (mirador) {
    tramo(.65f, .76f, ancho, 1, rgb(0x48677f));
    tramo(.76f, .91f, 1, 1, paper);
    tramo(.79f, .86f, 1, 1, cristal);
    tramo(.91f, 1, 1, .52f, techo);
    if (cerca) line(punto(0, 1), punto(0, 1.23f), ink, .065f * r);
  } else if (cupula) {
    tramo(.35f, .77f, 1, .77f, techo);
    tramo(.77f, 1, .77f, .36f, techo);
    tramo(.22f, .39f, .96f, .96f, cristal);
    if (cerca) {
      tri(punto(.38f, .39f), punto(.77f, .77f), punto(.97f, .39f), fade(ink, .23f));
      tramo(0, .34f, .17f, .17f, ink);
      line(punto(-.56f, .68f), punto(-.39f, .82f), paper, .09f * r);
    }
  } else {
    tramo(.89f, 1, 1, .68f, techo);
    tramo(.68f, .84f, 1, 1, cristal);
    if (cerca) {
      tramo(.15f, .24f, 1, 1, cristal);
      if (tipo >= 7) tramo(.42f, .51f, 1, 1, cristal);
      tramo(.89f, .94f, 1, .86f, rgb(0xb9cbd1));
      tramo(.97f, 1.07f, .44f, .44f, rgb(0x637b91));
      tramo(1.07f, 1.1f, .44f, .36f, paper);
      line(punto(-.72f, .72f), punto(-.37f, .72f), cyan, .06f * r);
    }
  }
}

// Dejar agua entre poblados sin desplazar sus centros ni modificar la simulación.
// El talud de la isla, la espuma y la marea llegan como máximo a 1,30 radios.
float RadioIsla(P at, float radio, const std::vector<CiudadVista>& ciudades) {
  float margen = 1.30f * radio + 32;
  for (size_t i = 0; i < ciudades.size(); ++i) {
    const auto& a = ciudades[i];
    const float x = at.x - a.x, y = at.y - a.y;
    for (size_t j = i + 1; j < ciudades.size(); ++j) {
      const auto& b = ciudades[j];
      const float dx = b.x - a.x, dy = b.y - a.y;
      const float t = std::clamp((x * dx + y * dy) / std::max(1.f, dx * dx + dy * dy), 0.f, 1.f);
      margen = std::min(margen, std::hypot(x - t * dx, y - t * dy));
    }
  }
  return std::clamp((margen - 32) / 1.30f, 0.f, radio);
}

#include "namek_relieve.inl"

namespace costa {
// La retícula solo reparte centros en el mundo. Cada radio queda limitado
// por el vecino más cercano, por el puerto y por las tres rutas marítimas.
constexpr float paso = 430;
P centro(int x, int y) {
  const unsigned n = tierra::variacion(x, y);
  return {(x + .5f) * paso + 244 * (namek::ruido(n + 51) - .5f),
          (y + .5f) * paso + 244 * (namek::ruido(n + 52) - .5f)};
}

float radio(int x, int y, P p, const std::vector<CiudadVista>& ciudades) {
  const unsigned n = tierra::variacion(x, y);
  float r = 65 + 141 * namek::ruido(n + 19);
  // Incluso con ambos centros desplazados al máximo, dos celdas no
  // contiguas distan al menos 616, más que 2 * 206 * 1,30 + 12.
  for (int j = y - 1; j <= y + 1; ++j)
    for (int i = x - 1; i <= x + 1; ++i) {
      if (i == x && j == y) continue;
      const auto q = centro(i, j);
      r = std::min(r, (std::hypot(q.x - p.x, q.y - p.y) - 12) / 2.60f);
    }
  for (const auto& c : ciudades)
    r = std::min(r, (std::hypot(c.x - p.x, c.y - p.y) - 193) / 1.30f);
  return r < 43 ? 0 : RadioIsla(p, r, ciudades);
}

// Las arboledas usan las mismas copas y sombras que el continente.
// Las raíces se agrupan sobre el eje largo del islote.
void arboleda(const Canvas& g, P p, float r, float h, int sem) {
  if (r < 88 || sem % 5 == 0) return;
  const float a = (sem % 17) * (tau / 17.f);
  const float lado = sem % 2 ? 1.f : -1.f;
  const P grupo[] = {radial(p, a, .31f * r * lado), radial(p, a, -.14f * r * lado),
                     radial(p, a + 1.57f, .11f * r * lado)};
  int orden[] = {0, 1, 2};
  const int n = 1 + sem % 3;
  std::sort(orden, orden + n, [&](int i, int j) {
    return namek::distancia2(g.cam, grupo[i]) > namek::distancia2(g.cam, grupo[j]);
  });
  const tierra::Paisaje paisaje{g};
  for (int k = 0; k < n; ++k) {
    const int i = orden[k];
    const P q = grupo[i];
    const float fondo = g.cam.forward(q.x, q.y);
    const float tam = r * (.13f - .023f * i);
    paisaje.barrio({q, h, tam, fondo, unsigned(sem + i), nullptr});
  }
}
}  // namespace costa

// El agua y el relieve usan listas independientes cuando los indices son de 16 bits.
size_t Canvas::terrain(size_t first) const {
  if (sb2::activo(*this)) return sb2::terreno(*this);
  if (v.bioma == BiomaMapa::NamekVerde) return namek::paisaje(*this, first);
  using B = BiomaMapa;
  const B b = v.bioma;
  const auto& pal = colors[std::clamp(int(b), 0, 6)];
  if (tierra::continente(b)) return tierra::Paisaje{*this}.pintar(first);
  const bool sea = b == B::NamekVerde || b == B::Archipielago;
  const float horizon = cam.horizonte();
  struct Object {
    P at;
    float depth;
    int seed;
    const CiudadVista* city;
    float radio = 0;
  };
  std::vector<Object> objects;
  objects.reserve(160);
  const float paso = sea ? costa::paso : 220;
  const int ix = int(std::floor(cam.x / paso)), iy = int(std::floor(cam.y / paso));
  for (int i = ix - 9; i <= ix + 9; ++i)
    for (int j = iy - 9; j <= iy + 9; ++j) {
      if (sea) {
        const P at = costa::centro(i, j);
        const float z = cam.forward(at.x, at.y);
        if (z < -cam.distance - 270 || z > 1830) continue;
        const float lateral = std::abs((at.x - cam.x) * cam.cs + (at.y - cam.y) * cam.sn);
        const float pendiente = std::max(600 - left, right - 600) / cam.focal;
        const float f = cam.cp * (cam.distance * cam.cp + z) + cam.sp * cam.height;
        if (lateral > (f + 270) * pendiente + 270) continue;
        // A 206 de radio la copa más alta no alcanza las 100 unidades.
        const float bajo = (900 - Camera::centroY) / cam.focal;
        if ((f + 270) * (cam.sp + bajo * cam.cp) < cam.height - 100) continue;
        const float r = costa::radio(i, j, at, v.ciudades);
        if (r < 43 || lateral > (f + 1.30f * r) * pendiente + 1.30f * r) continue;
        const int seed = int(tierra::variacion(i, j) % 997);
        objects.push_back({at, namek::distancia2(cam, at), seed, nullptr, r});
        continue;
      }
      const unsigned hash = (unsigned(i) * 73856093u) ^ (unsigned(j) * 19349663u);
      const int seed = int(hash % 997);
      P at{i * 220.f + 110, j * 220.f + 110};
      if (b != B::MetropoliOeste) at = offset(at, seed % 91 - 45.f, seed % 71 - 35.f);
      const float depth = cam.forward(at.x, at.y);
      const auto center = cam.project(at.x, at.y, 40);
      if (depth < -cam.distance || depth > 1830 || !onScreen(center, std::min(550.f, 240 * center.k))) continue;
      bool nearTown = false;
      for (auto& town : v.ciudades)
        if (std::hypot(town.x - at.x, town.y - at.y) < (b == B::MetropoliOeste ? 305 : 183)) {
          nearTown = true;
          break;
        }
      if (!nearTown) objects.push_back({at, depth, seed, nullptr});
    }
  for (auto& town : v.ciudades) {
    const P at{town.x, town.y};
    objects.push_back({at, sea ? namek::distancia2(cam, at) : cam.forward(at.x, at.y), 0, &town});
  }
  std::sort(objects.begin(), objects.end(), [](auto& l, auto& r) { return l.depth > r.depth; });
  for (size_t idx = first; idx < objects.size(); ++idx) {
    // Dejar sitio para una ciudad completa antes de abrir otra lista de 16 bits.
    if (sizeof(ImDrawIdx) == 2 && d->VtxBuffer.Size > 58000) return idx;
    const auto& o = objects[idx];
    const P at = o.at;
    if (o.city) {
      city(*o.city);
      continue;
    }
    const int i = o.seed;
    const Point p = cam.project(at.x, at.y);
    if (!p && !sea) continue;
    const float r = sea ? o.radio : 108.f + i % 33;
    if (r < 35) continue;
    if (b == B::MetropoliOeste) {
      distrito(at, i);
      continue;
    }
    if (b == B::OtroMundoNubes && i % 3 == 0) {
      for (int k = -2; k <= 2; ++k) {
        P cloud = offset(p.p, k * r * p.k * .58f, std::abs(k) * 9 * p.k);
        oval(cloud, r * p.k * .73f, .52f, pal.light);
        oval(offset(cloud, 0, -12 * p.k), r * p.k * .64f, .44f, paper);
      }
      continue;
    }
    // Alternar claros y arboledas en la pradera. Las mesas del cañón
    // se agrupan en espolones con pasos abiertos por el fondo del valle.
    if (b == B::LlanuraTierra && i % 3 != 0) continue;
    if (b == B::CanonRocoso && (i % 5 == 0 || std::abs(at.x - 260.f * std::sin(at.y * .004f)) < 150.f))
      continue;
    const float h = b == B::Archipielago ? std::min(10.f + i % 12, .30f * r)
                    : b == B::NamekVerde ? std::min(22.f + 10.f * (i % 4), .56f * r)
                    : b == B::CanonRocoso ? 35.f + i % 43 : 27.f + i % 31;
    const float altura = b == B::LlanuraTierra ? 0.f : h;
    if (altura > 0) land(at, r, altura, i);
    if (sea) costa::arboleda(*this, at, r, altura, i);
    if (b == B::CanonRocoso || b == B::Archipielago || b == B::OtroMundoNubes || i % 3 || r < 60) continue;
    const float copa = b == B::NamekVerde ? std::min(78.f, altura + 25 + i % 22) : altura + 39 + i % 29;
    const Point root = cam.project(at.x, at.y, altura), crown = cam.project(at.x, at.y, copa);
    if (root && crown) {
      const float size = crown.k * (b == B::NamekVerde ? 10.f : 19.f);
      line(root.p, crown.p, rgb(0x714833), std::max(1.f, 4 * root.k));
      line(root.p, crown.p, rgb(0xe4b67a), std::max(.7f, 1.5f * root.k));
      dot(crown.p, size, b == B::NamekVerde ? rgb(0x135264) : pal.shade);
      dot(offset(crown.p, -size * .16f, -size * .21f), size * .74f, b == B::NamekVerde ? rgb(0x278e98) : rgb(0x61ad47));
      dot(offset(crown.p, -size * .31f, -size * .47f), size * .27f, fade(paper, .35f));
    }
  }
  constexpr float niebla[] = {108, 121, 92, 148, 166, 192, 114};
  const float alcance = niebla[std::clamp(int(b), 0, 6)];
  const C bruma = !campo.oscuro ? pal.haze : b == B::NamekVerde ? rgb(0x356071)
                                       : cielo::tinteNocturno(campo);
  const C velo = b != B::Archipielago ? bruma : campo.oscuro ? cielo::nieblaMarina(campo) : rgb(0xc9dcf2);
  gradient({left, horizon}, {right, horizon + alcance}, fade(velo, .73f), fade(velo, 0));
  if (campo.oscuro)
    gradient({left, horizon}, {right, 900}, fade(bruma, .31f), fade(rgb(0x100d2e), .24f));
  return 0;
}

void Canvas::city(const CiudadVista& b) const {
  if (!onScreen(cam.project(b.x, b.y, 42), 420)) return;
  const bool namek = v.bioma == BiomaMapa::NamekVerde;
  const P at{b.x, b.y};
  const C state = b.destruida ? rgb(0x808689) : b.bajo_ataque ? red : b.curando ? green : cyan;
  const bool abierto = sb2::activo(*this);
  if (abierto) {
    if (!b.destruida) sb2::poblado(*this, b);
  } else if (tierra::continente(v.bioma))
    tierra::Paisaje{*this}.plaza(at);
  else if (namek)
    namek::isla(*this, at, 149, 26, unsigned(b.id) + 71, true);
  else
    land(at, 139, 26, b.id, true);
  // En mapa abierto la ciudad ya lleva su muro de luz: el anillo solo avisa de ataque o cura.
  if (!b.destruida && (!abierto || b.bajo_ataque || b.curando)) {
    const bool urbana = !abierto && v.bioma == BiomaMapa::MetropoliOeste;
    const float altura = urbana ? 48.f : 27.f, radio = urbana ? 110.f : 83.f;
    ring(at, altura, radio, fade(state, urbana ? .65f : .39f), urbana ? 12 : 8);
    ring(at, altura, radio, urbana ? gold : state, urbana ? 4 : 2);
    if (b.curando || b.bajo_ataque) {
      const float f = phase(t * .87f);
      ring(at, altura + 1 + 38 * f, radio - 10 * f, fade(state, 1 - f), 3);
    }
  }
  // Cuatro cupulas y una torre central. Ordenar tambien dentro del poblado.
  P houses[5] = {at};
  for (int i = 1; i < 5; ++i) houses[i] = radial(at, i * tau / 4, 54);
  std::sort(houses, houses + 5, [&](P l, P r) { return cam.forward(l.x, l.y) > cam.forward(r.x, r.y); });
  for (P q : houses) {
    if (abierto && !b.destruida) break;  // el poblado de volumen ya está pintado
    const Point p = cam.project(q.x, q.y, 26);
    if (!p) continue;
    const bool tower = std::hypot(q.x - at.x, q.y - at.y) < 1;
    const float r = (tower ? 25 : 17) * p.k;
    oval(p.p, 1.22f * r, .29f, fade(ink, .3f));
    bool lateral = std::abs(q.x - at.x) > 1;
    S tipo = namek ? (b.destruida ? S::city_namek_ruin
                      : tower     ? S::city_namek_shrine
                      : lateral   ? S::city_namek_ajissa
                                  : S::city_namek_hut)
                   : (b.destruida ? S::city_earth_ruin
                      : tower     ? S::city_earth_tower
                      : lateral   ? S::city_earth_block
                                  : S::city_earth_dome);
    float tam = (tower ? 3.6f : 2.8f) * r;
    if (sprite(tipo, offset(p.p, -tam * .5f, -tam * .9f), tam, tam)) continue;
    if (b.destruida) {
      oval(p.p, r, .4f, rgb(0x594644));
      continue;
    }
    auto local = [&](float x, float y) { return offset(p.p, x * r, y * r); };
    if (tower) {
      line(p.p, local(0, -2.62f), ink, r * .31f);
      line(p.p, local(0, -2.62f), paper, r * .24f);
      dot(local(0, -2.62f), r * .44f, ink);
      dot(local(0, -2.62f), r * .41f, paper);
      oval(local(0, -2.62f), r * .42f, .27f, rgb(0x258caf));
    }
    if (namek)
      for (int k : {-1, 1}) tri(local(k * .82f, -.5f), local(k * .43f, -.65f), local(k * .94f, -1.34f), paper);
    oval(local(0, -.35f), r, .72f, rgb(0x667686));
    oval(local(-.06f, -.4f), r * .9f, .71f, namek ? rgb(0xfff6df) : paper);
    oval(local(0, -.01f), r, .29f, rgb(0xc0c7ca));
    for (int k : {-1, 1}) box(local(k * .62f - .17f, -.52f), local(k * .62f + .17f, -.35f), rgb(0x28738b), r * .05f);
    box(local(-.17f, -.26f), local(.17f, .23f), ink, .1f * r);
    if (r > 11) {
      // Alero, doble puerta y brillo de los ventanales sobre la cara en sombra.
      line(local(-.83f, -.09f), local(.83f, -.09f), rgb(0x405278), r * .065f);
      line(local(0, -.22f), local(0, .18f), rgb(0x7793ad), r * .035f);
      for (int lado : {-1, 1})
        line(local(lado * .61f - .11f, -.48f), local(lado * .61f + .11f, -.48f),
             campo.oscuro ? gold : cyan, .06f * r);
      if (namek && !tower) {
        const P copa = local(1.05f, -1.6f);
        line(local(.98f, 0), copa, rgb(0xe7d7a4), .09f * r);
        dot(copa, r * .37f, rgb(0x134057));
        dot(local(1, -1.68f), r * .29f, rgb(0x2cabac));
        dot(local(.91f, -1.76f), r * .12f, rgb(0x93f6cd));
      }
    }
    if (b.bajo_ataque)
      for (int i = 0; i < 4; ++i) {
        float f = phase(t * .86f + i * .25f + q.x);
        P smoke = local(.64f * f + .18f * std::sin(i + t), -.76f - 2 * f);
        dot(smoke, r * (.2f + .5f * f), fade(ink, .78f * (1 - f)));
        line(smoke, offset(smoke, -2, 7), fade(gold, 1 - f), 2);
      }
  }
  const auto base = cam.project(b.x, b.y, 26);
  if (!base) return;
  const float r = 92 * base.k;
  // En campo abierto la cúpula solo aparece cuando informa de algo: ataque o cura.
  if (!b.destruida && (!abierto || b.bajo_ataque || b.curando)) {
    P beacon = offset(base.p, 0, -r * 1.22f);
    if (!sprite(S::city_beacon, offset(beacon, -r * .17f, -r * .61f), r * .34f, r * .87f,
                fade(cyan, .7f + .23f * std::sin(t * 3))))
      line(beacon, offset(beacon, 0, -r * .55f), fade(cyan, .64f), 3);
    const float pulso = .5f + .5f * std::sin(v.reloj_anim * (b.bajo_ataque ? 10.f : 3.f) + b.id);
    const float fuerza = b.bajo_ataque ? .42f + .49f * pulso : .52f + .18f * pulso;
    const C escudo = b.bajo_ataque ? rgb(0xff937d) : b.curando ? rgb(0x82ffab) : paper;
    if (!sprite(S::city_shield_dome, offset(base.p, -r, -r * 1.12f), 2 * r, r * 1.45f, fade(escudo, fuerza))) {
      P c = offset(base.p, 0, -r * .39f);
      oval(c, r, .72f, fade(cyan, .1f));
      oval(c, r, .72f, fade(state, fuerza), 2);
    }
  }
  // El original (0881E90C) cambia el aspecto en 100, 80, 50, 30 y 0 %: humo leve, humareda, tres, y fuego.
  if (const int humos = b.destruida || b.hp_pct < 50 ? 3 : b.hp_pct < 100 ? 1 : 0) {
    const float leve = !b.destruida && b.hp_pct >= 80 ? .6f : 1.f;
    for (int i = humos == 1; i < (humos == 1 ? 2 : 3); i++) {
      float f = phase(t * .79f + i * .31f);
      P o = offset(base.p, (i - 1) * r * .4f, -r * (b.destruida ? .06f : .38f));
      P p = offset(o, r * .23f * f, -r * (.35f + f));
      if (!icon(f < .5f ? S::city_smoke_0 : S::city_smoke_1, p, leve * r * (.24f + .21f * f), fade(paper, 1 - f)))
        dot(p, leve * r * .19f, fade(ink, .52f * (1 - f)));
      if (!b.destruida && b.hp_pct >= 30) continue;
      if (!icon(phase(t * 4 + i * .3f) < .5f ? S::city_fire_0 : S::city_fire_1, o, .23f * r))
        tri(offset(o, -.1f * r, 0), offset(o, 0, -r * (.26f + .08f * f)), offset(o, .11f * r, 0), orange);
    }
  }
}

void Canvas::ball(P p, int stars, float r) const {
  dot(p, r + 3, ink);
  if (!stars) {
    dot(offset(p, 0, 2), r, rgb(0x78a766));
    dot(offset(p, 0, -2), r * .92f, rgb(0x0b201f));
    return;
  }
  dot(p, r + 6, fade(gold, .28f));
  dot(p, r, rgb(0xfff69d));
  dot(p, r * .93f, rgb(0xd35805));
  dot(offset(p, 0, -r * .09f), r * .83f, orange);
  dot(offset(p, -r * .13f, -r * .21f), r * .63f, gold);
  stars = std::clamp(stars, 1, 7);
  for (int i = 0; i < stars; ++i) {
    const P q = stars == 1 || i == 6 ? p : radial(p, -tau / 4 + i * tau / std::min(stars, 6), r * .47f);
    const float size = r * (stars == 1 ? .35f : .19f);
    for (int j = 0; j < 5; ++j) {
      float angle = tau * j / 5 - tau / 4;
      tri(radial(q, angle - .95f, size * .49f), radial(q, angle, size), radial(q, angle + .95f, size * .49f),
          rgb(0xb3200c));
    }
    dot(q, size * .37f, rgb(0xb3200c));
  }
  oval(offset(p, -.48f * r, -.57f * r), r * .21f, .66f, paper);
}
void Canvas::portrait(P p, float r, const retratos::Retrato& cara, C color, const std::string& initials) const {
  dot(p, r + 4, ink);
  dot(p, r + 2, color);
  dot(p, r, ink);
  if (cara) {
    const auto c = retratos::Recortar(cara, 1);  // ningún círculo estira la imagen
    d->AddImageRounded(c.tex, px(offset(p, -r, -r)), px(offset(p, r, r)), c.uv0, c.uv1, IM_COL32_WHITE, r * s);
  } else {
    d->AddQuadFilled(px(offset(p, 0, -r)), px(offset(p, r * .8f, 0)), px(offset(p, 0, r)), px(offset(p, -r * .8f, 0)),
                     fade(color, .65f));
    label(p, initials.empty() ? "?" : initials, r, 1.65f * r);
  }
}
void Canvas::effect(P p, TipoFxVista type, float f) const {
  f = std::clamp(f, 0.f, 1.f);
  float r = 10 + f * 62;
  using F = TipoFxVista;
  switch (type) {
    case F::Impacto:
      oval(p, r, .8f, fade(gold, 1 - f), 3);
      for (int i = 0; i < 9; i++)
        line(radial(p, i * tau / 9, r * .45f), radial(p, i * tau / 9, r * (1 + i % 2 * .4f)), fade(paper, 1 - f), 3);
      break;
    case F::Rayo: {
      P q = offset(p, 0, -150);
      for (int i = 1; i <= 6; i++) {
        P next = offset(p, i == 6 ? 0 : 14 * std::sin(12 * f + i * 4), 25.f * i - 150);
        line(q, next, fade(cyan, 1 - f), 9);
        line(q, next, fade(paper, 1 - f), 3);
        q = next;
      }
      break;
    }
    case F::Cura:
      p.y -= r;
      line(offset(p, -10, 0), offset(p, 10, 0), fade(green, 1 - f), 6);
      line(offset(p, 0, -10), offset(p, 0, 10), fade(green, 1 - f), 6);
      break;
    case F::Radar:
      oval(p, r * 4, .65f, fade(cyan, 1 - f), 3);
      break;
    case F::Refuerzo: {
      const float k = (1 - f) * (1 - f);
      auto q = offset(p, 0, -180 * k);
      line(offset(q, 0, -64), q, fade(red, .62f * (1 - f)), 9);
      line(offset(q, 0, -56), q, fade(paper, 1 - f), 3);
      oval(q, 16 + 34 * f, .35f, fade(gold, 1 - f), 3);
      label(offset(q, 0, -23), "!", 30, 30, fade(red, 1 - f));
      break;
    }
    case F::Recogida:
      for (int k = 0; k < 6; ++k) {
        const auto q = radial(offset(p, 0, -47 * f), k * tau / 6 + f, r, .62f);
        line(offset(q, -5, 0), offset(q, 5, 0), fade(gold, 1 - f), 2);
        line(offset(q, 0, -7), offset(q, 0, 7), fade(paper, 1 - f), 2);
      }
      break;
    case F::Alerta:
      oval(p, r, 1, fade(red, 1 - f), 4);
      label(p, "!", 34, 24, fade(red, 1 - f));
      break;
  }
}

void Canvas::orderIcon(P icon, int i, C c) const {
  if (i == 0) {
    oval(icon, 11, 1, c, 2);
    dot(icon, 4, c);
  }
  if (i == 1) {
    for (int j : {-1, 1}) {
      line(offset(icon, 0, -11), offset(icon, j * 11, -7), c, 3);
      line(offset(icon, j * 11, -7), offset(icon, j * 8, 6), c, 3);
      line(offset(icon, j * 8, 6), offset(icon, 0, 12), c, 3);
    }
  }
  if (i == 2) {
    oval(icon, 12, .65f, c, 2);
    dot(offset(icon, 12, 0), 4, c);
  }
  if (i == 3) {
    line(offset(icon, -10, 0), offset(icon, 10, 0), c, 5);
    line(offset(icon, 0, -10), offset(icon, 0, 10), c, 5);
  }
  if (i == 4)
    for (int j : {-5, 5})
      for (int k : {-1, 1}) line(offset(icon, j - 4, k * 9), offset(icon, j + 4, 0), c, 3);
}

void Canvas::markers(const std::vector<FiguraVuelo>& figuras) const {
  if (v.radar_pulso > 0) {
    const float f = 1 - std::clamp(v.radar_pulso, 0.f, 1.f);
    for (int i = 0; i < 2; ++i) {
      const float r = 30 + f * std::hypot(v.ancho, v.alto) * .55f - i * 24;
      ring({v.jugador_x, v.jugador_y}, 61, r, fade(i ? green : cyan, (1 - f) * .84f), i ? 2 : 5);
    }
  }
  for (auto& b : v.bolas) {
    if (!b.descubierta || b.recogida) continue;
    const Point p = cam.project(b.x, b.y, 62 + 4 * std::sin(t * 3));
    if (!onScreen(p, 25)) continue;
    const float r = std::clamp(11 * p.k, 9.f, 22.f);
    dot(p.p, 2 * r, fade(gold, .21f + .12f * std::sin(7 * t)));
    const bool nativa = b.estrellas == 1 && chrome::Dibujar(d, chrome::Pieza::Esfera,
        px(offset(p.p, -r, -r)), px(offset(p.p, r, r)));
    if (!nativa && !icon(S::pickup_dball, p.p, r * 1.25f)) ball(p.p, b.estrellas, r);
    P glint = radial(p.p, t * 2, r);
    for (int k = 0; k < 4; ++k) line(glint, radial(glint, k * tau / 4, 9), paper, 2);
  }
  for (auto& e : v.fx) {
    if (e.tipo == TipoFxVista::Radar && v.radar_pulso > 0) continue;
    Point p = cam.project(e.x, e.y, 75);
    if (onScreen(p, 90)) effect(p.p, e.tipo, e.t);
  }
  if (campo.flash > 0) {
    const float f = std::clamp(campo.flash / .7f, 0.f, 1.f);
    const float r = 62 + 65 * (1 - f);
    const P q = centroPiloto();
    if (!chrome::Dibujar(d, chrome::Pieza::Destello, px(offset(q, -r, -r)), px(offset(q, r, r)), fade(gold, f)))
      icon(S::pickup_flash, q, r, fade(paper, f));
    oval(q, r * 1.18f, .68f, fade(gold, f * .72f), 3);
  }
  if (campo.semilla > 0) {
    const float f = std::clamp(campo.semilla / .8f, 0.f, 1.f);
    const P q = offset(centroPiloto(), 93, 24 + f * f * 101);
    icon(S::pickup_senzu_pouch, q, 41 + 8 * std::sin(f * tau * .5f), fade(paper, std::min(1.f, f * 3)));
    for (int i = 0; i < 3; ++i)
      effect(radial(q, i * tau / 3, 54), TipoFxVista::Cura, phase(1 - f + i / 3.f));
  }
  if (!v.mostrar_hud_completo) return;

  // Primero los contactos de mundo, luego los trazos y al final todas las placas.
  // Los retratos, barras y SOS forman parte de la huella de cada placa.
  struct Marca {
    P ancla, origen;
    const CiudadVista* ciudad;
    const UnidadVista* unidad;
    C color;
    int prioridad;
    P sitio{0, -1};
  };
  std::vector<Marca> marcas;
  std::vector<ZonaVuelo> ocupadas;
  const auto piloto = zonaPiloto();
  if (player) ocupadas.push_back(piloto);
  if (v.tiempo_max > 0) ocupadas.push_back({457, 15, 743, 106});
  if (v.medidor_buu >= 0) ocupadas.push_back({457, yBuu(), 743, yBuu() + 39});
  if (v.pausa) ocupadas.push_back({495, 160, 705, 202});
  if (v.orden_rueda_abierta) ocupadas.push_back({375, 206, 825, 656});
  if (!v.aviso_comlink.empty()) ocupadas.push_back(zonaAviso());
  const float yLista = v.ciudades.empty() ? 14 : 68 + std::min(349.f, 72.f * v.ciudades.size());
  if (!v.ciudades.empty())
    ocupadas.push_back({left, 14, left + std::min(356.f, (right - left) * .25f), yLista});
  const int libres = aliadosLibres();
  if (!v.batallas_curso.empty() && libres) {
    const auto primera = ficha(yLista, libres, 0), ultima = ficha(yLista, libres, libres - 1);
    ocupadas.push_back({primera.x, primera.y, primera.x + primera.w, ultima.y + ultima.h});
  }
  for (const auto& f : figuras) {
    const P p = f.q.p;
    ocupadas.push_back({p.x - .8f * f.hh, p.y - f.hh, p.x + .8f * f.hh, p.y + f.hh});
  }
  for (const auto& b : v.ciudades) {
    const Point q = cam.project(b.x, b.y, v.bioma == BiomaMapa::MetropoliOeste ? 146 : 100);
    if (!onScreen(q)) continue;
    const bool critica = !b.destruida && (b.bajo_ataque || b.hp_pct <= 30);
    marcas.push_back({q.p, offset(q.p, 0, -46), &b, nullptr, critica ? red : gold, critica ? 2 : 5});
  }
  std::vector<P> choques;
  for (size_t i = 0; i < v.unidades.size(); ++i) {
    const auto& u = v.unidades[i];
    if (!u.bando || !visible(u) || u.hp <= 0) continue;
    const Point q = cam.project(u.x, u.y, 82);
    if (!onScreen(q)) continue;
    const C rim = u.bando == 1 ? cyan : u.bando == 3 ? purple : red;
    const auto f = std::find_if(figuras.begin(), figuras.end(), [&](const auto& a) { return a.u == &u; });
    const float radio = u.en_combate ? 43.f : 19.f;
    ocupadas.push_back({q.p.x - radio, q.p.y - radio, q.p.x + radio, q.p.y + radio});
    const P origen = f == figuras.end() ? offset(q.p, 0, -63) : offset(f->q.p, 0, -f->hh - 44);
    const bool foco = int(i) == v.foco_aliado_idx || int(i) == v.foco_enemigo_idx;
    // En un encuentro cada guía acaba en su figura, no en el centro de la otra guía.
    const P destino = u.en_combate && f != figuras.end() ? f->q.p : q.p;
    marcas.push_back({destino, origen, nullptr, &u, rim, u.pidiendo_sos ? 0 : foco ? 1 : u.en_combate ? 3 : 4});
    if (u.en_combate) {
      // Un único destello para los dos contendientes en el mismo contacto.
      if (std::any_of(choques.begin(), choques.end(), [&](P a) {
            return std::abs(a.x - q.p.x) < 1 && std::abs(a.y - q.p.y) < 1;
          })) continue;
      choques.push_back(q.p);
      constexpr S choque[] = {S::map_clash_0, S::map_clash_1, S::map_clash_2, S::map_clash_3};
      if (!icon(choque[int(phase(t * 2.5f) * 4)], q.p, 43)) effect(q.p, TipoFxVista::Impacto, phase(t * 2.5f));
    }
    dot(q.p, 6, ink);
    dot(q.p, 4, rim);
    icon(S::unit_ring_glow, q.p, 19, rim);
  }
  std::stable_sort(marcas.begin(), marcas.end(), [](const Marca& a, const Marca& b) {
    return a.prioridad < b.prioridad;
  });
  const float r = std::min(187.f, (right - left) * .117f);
  const P radar{right - r - 24, r + 23};
  for (auto& m : marcas) {
    const float arriba = m.ciudad ? 19.f : m.unidad->pidiendo_sos ? 48.f : 29.f;
    const float abajo = m.ciudad ? 17.f : 35.f, anchoIzq = m.ciudad ? 90.f : 113.f;
    const float x = std::clamp(m.origen.x, left + 120, right - 120);
    const float y = std::clamp(m.origen.y, arriba + 8, 521.f);
    // Sin guías largas: si no cabe cerca de su contacto, sólo se muestra lo urgente.
    const float lejos = m.ciudad ? 130.f : 200.f;
    float mejor = m.prioridad ? lejos * lejos : 1e9f;
    // Buscar cerca del ancla. Si está saturada, quedan el contacto y el radar.
    const float anchoDer = m.ciudad ? 90.f : 102.f;
    // Incluir los dos huecos junto al reloj incluso entre pasos de la rejilla.
    for (int i = 0; i <= 26; ++i) {
      const float col = i == 25 ? 457 - 7 - anchoDer :
                        i == 26 ? 743 + 7 + anchoIzq : x + (i % 2 ? -57 : 57) * ((i + 1) / 2);
      if (col < left + 119 || col > right - anchoDer - 6 || std::abs(col - x) > 684) continue;
      if ((col - m.origen.x) * (col - m.origen.x) >= mejor) continue;
      for (int j = -1; j <= 40; ++j) {
        const P p{col, j < 0 ? arriba + 6 : y + (j % 2 ? -24 : 24) * ((j + 1) / 2)};
        const ZonaVuelo z{p.x - anchoIzq, p.y - arriba, p.x + anchoDer, p.y + abajo};
        if (z.y0 < 6 || z.y1 > 556) continue;
        const float dx = p.x - m.origen.x, dy = p.y - m.origen.y;
        const float coste = dx * dx + dy * dy;
        if (coste >= mejor) continue;
        const float rx = radar.x - std::clamp(radar.x, z.x0, z.x1);
        const float ry = radar.y - std::clamp(radar.y, z.y0, z.y1);
        if (rx * rx + ry * ry < (r + 26) * (r + 26)) continue;
        if (std::any_of(ocupadas.begin(), ocupadas.end(), [&](ZonaVuelo b) { return z.cruza(b, 7); })) continue;
        mejor = coste;
        m.sitio = p;
      }
    }
    const P p = m.sitio;
    if (p.y < 0) continue;
    ocupadas.push_back({p.x - anchoIzq, p.y - arriba, p.x + anchoDer, p.y + abajo});
    if (m.ciudad) continue;
    // Desde la placa, detener la guía antes de entrar en la reserva del piloto.
    P q = m.ancla;
    if (player) {
      auto entrada = [](float desde, float hasta, float lo, float hi) {
        if (desde < lo) return hasta <= lo ? 1.f : (lo - desde) / (hasta - desde);
        if (desde > hi) return hasta >= hi ? 1.f : (hi - desde) / (hasta - desde);
        return 0.f;
      };
      const float k = std::max(entrada(p.x, q.x, piloto.x0 - 4, piloto.x1 + 4),
                               entrada(p.y, q.y, piloto.y0 - 4, piloto.y1 + 4));
      q = {std::lerp(p.x, q.x, k), std::lerp(p.y, q.y, k)};
    }
    line(q, p, fade(ink, .5f), 2.5f);
    line(q, p, fade(m.color, .7f), 1.2f);
  }
  for (const auto& m : marcas) {
    const P p = m.sitio;
    if (p.y < 0) continue;
    if (m.ciudad) {
      const auto& b = *m.ciudad;
      C c = b.destruida ? rgb(0x808689) : gold;
      if (!sprite(b.bajo_ataque || b.hp_pct <= 30 ? S::city_plate_crit : S::city_plate_ok, offset(p, -84, -17), 168, 34))
        panel(offset(p, -84, -17), 168, 34, c, b.bajo_ataque ? rgb(0xbf2520) : rgb(0x762717), 12);
      label(p, b.nombre, 22, 126);  // su salud ya está en la lista de ciudades
      continue;
    }
    const auto& u = *m.unidad;
    const bool enemy = u.bando >= 2;
    const C rim = m.color;
    if (!sprite(enemy ? S::unit_plate_enemy : S::unit_plate_ally, offset(p, -89, -21), 190, 42))
      panel(offset(p, -89, -21), 190, 42, rim, enemy ? rgb(0x61253f) : rgb(0x126793));
    portrait(offset(p, -84, 0), 24, u.retrato, rim, u.iniciales);
    orderIcon(offset(p, -41, 0), enemy ? 0 : int(u.orden), rim);
    label(offset(p, 33, 0), u.nombre, 22, 116);
    bar(offset(p, -57, 22), 147, 8, ratio(u.hp, u.hp_max), enemy ? rim : green);
    if (u.pidiendo_sos) label(offset(p, 0, -33), "SOS", 24, 72, red);
  }
}

// Banco de aura B3 (82322950). AMB 0, ACE 10, igual que 820BB1E8.
// El mapa no tiene gestor de combate. Leer los emisores en memoria del host
// evita tocar el estado de la escena invitada mientras se dibuja el HUB.
struct CapaAura {
  std::string textura;
  bool estela;
  float vida, largo, ancho, punta;
  P uv0, uv1;
};
static std::vector<CapaAura> LeerAura(int banco) {
  namespace ui = ingame::native_ui;
  const auto root = HostDataRoot();
  if (root.empty()) return {};
  const auto b = ui::LeerEntrada(root / (settings::Region() == "eu" ? "eu" : "us") / "data_cmn.afs", banco);
  auto u = [&](size_t p) -> uint32_t {
    if (p + 4 > b.size()) return 0;
    return uint32_t(b[p]) << 24 | uint32_t(b[p + 1]) << 16 | uint32_t(b[p + 2]) << 8 | b[p + 3];
  };
  auto amb = [&](size_t p, unsigned n) -> size_t {
    if (u(p) != 0x23414d42 || n >= u(p + 16)) return b.size();
    return p + u(p + u(p + 20) + n * 16);
  };
  const auto ace = amb(amb(0, 0), 10);
  if (u(ace) != 0x23414345 || u(ace + 8) > 128) return {};
  std::vector<CapaAura> capas;
  for (size_t e = u(ace + 12), i = 0; e && i < u(ace + 8); ++i, e = u(ace + e + 40)) {
    const size_t p = ace + u(ace + e + 36);
    const bool cola = u(p + 4) == 0x20002;
    if ((!cola && u(p + 4) != 0x20000) || !(u(p + 8) & 0x1000)) continue;
    const size_t tex = cola ? 196 : 164;
    const int ordinal = survivors::fxreal::OrdinalAtlas(banco, int(u(p + tex)));
    if (ordinal < 0 || ordinal >= 512) continue;
    auto f = [&](size_t k) {
      float v = std::bit_cast<float>(u(p + k));
      return std::isfinite(v) && v >= 0 && v <= 256 ? v : 0.f;
    };
    if (!f(92) || !f(104)) continue;
    capas.push_back({"fxreal/" + std::to_string(banco) + "/" + std::to_string(ordinal),
                     cola,
                     f(92),
                     f(96),
                     f(104),
                     f(112),
                     {f(tex + 4), f(tex + 8)},
                     {f(tex + 12), f(tex + 16)}});
  }
  if (capas.empty() || !ui::CombatAtlas(banco)) return {};
  return capas;
}

// Sombreado de los luchadores nativos: la luz de combate (en vista). Sin su brillo HD de borde: suma blanco puro por
// triángulos y, a este tamaño, dejaba una franja blanca dentada junto al contorno.
struct LuzNativa {
  ps2::LuzCombate luz{{-.57735f, .57735f, .57735f}, 0.f};
  bool puesta;
  explicit LuzNativa(bool activa) : puesta(activa) {
    if (activa) ps2::PonerLuzCombate(&luz);
  }
  LuzNativa(const LuzNativa&) = delete;
  LuzNativa& operator=(const LuzNativa&) = delete;
  ~LuzNativa() {
    if (puesta) ps2::PonerLuzCombate(nullptr);
  }
};

// Poner ya aplica el rumbo. Deshacerlo antes de inclinar la malla sobre
// sus ejes y reponerlo antes de proyectar. Las normales siguen al cuerpo.
void OrientarVuelo(ps2::Camara& cam, float giro, float pitch, float banco,
                   int clip, int previo, float edad) {
  const float cg = std::cos(giro), sg = std::sin(giro);
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  const float cr = std::cos(banco), sr = std::sin(banco);
  auto avance = [](int c) {
    return c == 5 ? .19f : c == 1 ? .12f : c == 2 ? .045f : c == 4 ? -.065f : 0.f;
  };
  const float u = std::clamp(edad / (clip == 3 ? kCuadrosFrenado / 60.f : .20f), 0.f, 1.f);
  const float angulo = std::lerp(avance(previo < 0 ? clip : previo), avance(clip), u * u * (3 - 2 * u))
                     - (clip == 3 ? .10f * std::sin(tau * .5f * u) : 0.f);
  const float ca = std::cos(angulo), sa = std::sin(angulo);
  auto eje = [&](int i, float x, float y, float z) {
    const float lateral = cg * x - sg * z, frente = sg * x + cg * z;
    const float arriba = ca * y - sa * frente, proa = sa * y + ca * frente;
    const float dx = cr * lateral - sr * arriba, dy = sr * lateral + cr * arriba;
    const float dz = -sg * dx + cg * proa;
    cam.m[i] = cg * dx + sg * proa;
    cam.m[i + 1] = cp * dy - sp * dz;
    cam.m[i + 2] = sp * dy + cp * dz;
  };
  eje(0, 1, 0, 0);
  eje(4, 0, 1, 0);
  eje(8, 0, 0, 1);
}

// En 16 bits cada figura tiene su lista hija. Si rebasa 65535 vértices, dividirla en su lugar
// como en los menús, sin enviar tandas a ventanas raíz por encima del piloto y del HUD.
bool FiguraMapa(ImDrawList* dl, ImVec2 p0, ImVec2 p1, const FiguraVuelo& f, float t, float giro,
                const AnimFigura* anim, float pitch) {
  if (!dl || f.relativa <= 0 || p1.x <= p0.x || p1.y <= p0.y) return false;
  const int id = f.u->b3_id, forma = f.u->b3_forma;
  static ps2::Escena escena;
  escena.Empezar();
  ps2::Camara cam;
  cam.ok = true;
  cam.h = {(p1.x - p0.x) * .5f, (p1.y - p0.y) * .5f};
  cam.c = {p0.x + cam.h.x, p0.y + cam.h.y};
  cam.fov = .48f;
  cam.m[0] = cam.m[5] = cam.m[10] = cam.m[15] = 1;
  cam.m[14] = -cam.Foco() * 11.6f / cam.h.y;
  int clip = 102, previo = -1;
  float t_previo = 0, mezcla = 0;
  if (anim) {
    // Cabeceo de la cámara del mapa y alabeo en torno a la cintura, como el piloto. De frente
    // a la cámara el mismo alabeo se ve al revés; de perfil apenas se aprecia.
    const float roll = -std::cos(giro) * anim->alabeo;
    const float cp = std::cos(pitch), sp = std::sin(pitch), cr = std::cos(roll), sr = std::sin(roll);
    cam.m[0] = cr, cam.m[4] = sr * cp, cam.m[8] = -sr * sp;
    cam.m[1] = -sr, cam.m[5] = cr * cp, cam.m[9] = -cr * sp;
    cam.m[6] = sp, cam.m[10] = cp;
    if (MapasSb2() && f.vuelo && f.u->despido < 0 && pitch > .1f)
      OrientarVuelo(cam, giro, pitch - .055f, anim->alabeo, anim->clip, anim->previo, anim->edad());
    // Los clips en bucle se desfasan por unidad; arranque y frenado empiezan en su primer cuadro.
    auto bucle = [](int c) { return c == 0 || c == 2 || c == 5; };
    const float desfase = .37f * f.u->id;
    clip = 100 + anim->clip;
    t = anim->edad() + (bucle(anim->clip) ? desfase : 0);
    mezcla = anim->mezcla();
    if (anim->previo >= 0 && mezcla < 1) {
      previo = anim->previo;
      t_previo = anim->tiempo_previo + anim->edad() + (bucle(previo) ? desfase : 0);
    }
  }
  const LuzNativa luz(anim != nullptr);
  // Despedido: golpe, caída y vuelta en pie con el banco normal. Mientras ese banco carga, el de vuelo.
  bool despedida = false;
  if (f.u->despido >= 0) {
    constexpr float kGolpe = .3f, kLevanta = 1.4f, kMezcla = .13f;
    const float e = f.u->despido / 60.f;
    const int c = e < kGolpe ? 4 : e < kLevanta ? 5 : 6;
    const float desde = c == 4 ? 0 : c == 5 ? kGolpe : kLevanta;
    despedida = pasarela::nave::DibujarFiguraB3En(
        &escena, cam, id, forma, {0, -10, 0}, 20 / f.relativa, giro, c, e - desde, trunks20::Figura(id, forma),
        c == 4 ? kGolpe : c == 5 ? kLevanta - kGolpe : kDespidoTicks / 60.f - kLevanta, -1.f, c == 4 ? -1 : c - 1, 10.f,
        std::min(1.f, (e - desde) / kMezcla)) && escena.Cuantos();
  }
  if (!despedida && !pasarela::nave::DibujarFiguraB3En(&escena, cam, id, forma, {0, -10, 0}, 20 / f.relativa, giro,
                                         f.vuelo ? clip : 0, t, trunks20::Figura(id, forma), 0.f, -1.f, previo,
                                         t_previo, mezcla)) return false;
  if (!escena.Cuantos()) return false;
  heroe::tandas::Preparar(dl);
  contorno::Pintar(escena, dl);
  if (!escena.Pintados()) return false;
  static std::set<int> vistos;
  if (vistos.insert((id * 64 + forma) * 2 + int(f.vuelo)).second)
    REXLOG_INFO("dbz3 another_road: modelo mapa id={} forma={} listo y dibujado clip={} tris={}",
                id, forma, f.vuelo ? clip : 0, escena.Pintados());
  return true;
}

std::vector<FiguraVuelo> Canvas::models() const {
  std::vector<FiguraVuelo> items;
  if (!GraficosDisponiblesAR() || !player) return items;
  // Escala a la distancia nominal del piloto, incluso si queda detrás de la cámara en la introducción.
  const float escala = cam.focal / cam.distance;
  for (const auto& u : v.unidades) {
    if (!u.bando || !TieneBancoVuelo(u.b3_id) || u.hp <= 0 || !visible(u)) continue;
    const Point q = cam.project(u.x, u.y, 82 + (u.despido < 0 ? 0 : AltoDespido(float(u.despido))));
    // El barrido puede dejar al piloto y al equipo fuera de plano. Adelantar esas lecturas
    // sólo en los huecos que no necesiten los que ya están dentro.
    if (onScreen(q, 38) || campo.paneo > 0) items.push_back({&u, q});
  }
  std::stable_sort(items.begin(), items.end(), [&](const auto& a, const auto& b) {
    if (onScreen(a.q) != onScreen(b.q)) return onScreen(a.q);
    return a.q.k > b.q.k;
  });
  constexpr size_t limite = 5;
  if (items.size() > limite) {
    // Garantizar al menos una figura de cada bando si ambos están en cuadro.
    auto otro = std::find_if(items.begin(), items.end(), [&](const auto& f) {
      return onScreen(f.q) && (f.u->bando == 1) != (items.front().u->bando == 1);
    });
    if (otro != items.end() && otro >= items.begin() + limite) items[limite - 1] = *otro;
    items.resize(limite);
  }
  static std::set<int> pedidos;
  for (auto& f : items) {
    const int id = f.u->b3_id, forma = f.u->b3_forma;
    // Ambas consultas son asíncronas. La malla no depende de que haya terminado el banco de vuelo.
    f.relativa = pasarela::nave::AltoVueloAR(id, forma);
    f.vuelo = f.relativa > 0;
    if (f.relativa <= 0 && pedidos.insert(id * 64 + forma).second)
      REXLOG_INFO("dbz3 another_road: modelo mapa id={} forma={} pedido (aun no listo)", id, forma);
    f.hh = std::clamp(95 * f.q.k / escala, 38.f, 135.f);
    // Dos combatientes comparten ancla. Separar sólo las figuras, dejando el choque en el contacto.
    if (f.u->en_combate && onScreen(f.q)) {
      f.hh = std::min(f.hh, 61.f);
      const float lado = .8f * f.hh;
      const float centro = std::clamp(f.q.p.x, left + 2 * lado + 6, right - 2 * lado - 6);
      f.q.p.x = centro + (f.u->bando == 1 ? -1.f : 1.f) * (lado + 6);
    }
  }
  std::erase_if(items, [&](const auto& f) { return !onScreen(f.q, .8f * f.hh); });
  std::reverse(items.begin(), items.end());  // Los cercanos se pintan al final.
  return items;
}

// Polvo y líneas de velocidad por el camino ya recorrido por un rival despedido.
void Canvas::estelaDespido(const FiguraVuelo& f) const {
  const auto& u = *f.u;
  if (u.despido <= 0) return;
  const float hecho = AvanceDespido(float(u.despido));
  auto antes = [&](float ticks) {
    const float d = hecho - AvanceDespido(u.despido - ticks);
    return cam.project(u.x - u.despido_x * d, u.y - u.despido_y * d, 82 + AltoDespido(u.despido - ticks));
  };
  const float fuerza = 1 - float(u.despido) / kDespidoTicks;
  if (const Point cola = antes(9); cola)
    for (int i = -2; i <= 2; ++i)
      line(offset(cola.p, 0, i * .22f * f.hh), offset(f.q.p, 0, i * .22f * f.hh), fade(paper, .75f * fuerza * fuerza), 3);
  for (int i = 8; i >= 1; --i) {
    if (i * 5 > u.despido + 4) continue;
    const Point q = antes(i * 5.f);
    if (!onScreen(q)) continue;
    const P p = offset(q.p, 0, .35f * f.hh - 2.f * i);
    const float r = f.hh * (.24f + .05f * i), a = fuerza * (1 - i / 9.f);
    if (!icon(i % 2 ? S::city_smoke_0 : S::city_smoke_1, p, r, fade(paper, a))) dot(p, .7f * r, fade(paper, .5f * a));
  }
}

// Aros que recorren el cuerpo de la cabeza a los pies durante la acometida. La mitad
// trasera va antes de la figura y la delantera después: así la rodean.
void Canvas::anillos(bool frente) const {
  const P c = centroPiloto();
  const float roll = alabeoPiloto(), cr = std::cos(roll), sr = std::sin(roll);
  for (int i = 0; i < 3; ++i) {
    const float f = phase(t * 1.6f + i / 3.f), y = -95 + 215 * f, r = 62 + 46 * f;
    const float a = .7f * std::sin(f * tau * .5f);
    P prev{};
    for (int j = 0; j <= 16; ++j) {
      const float g = tau * .5f * j / 16;
      const float dx = r * std::cos(g), dy = y + (frente ? .28f : -.28f) * r * std::sin(g);
      const P q = offset(c, dx * cr - dy * sr, dx * sr + dy * cr);
      if (j) {
        line(prev, q, fade(gold, a * .55f), 9);
        line(prev, q, fade(paper, a), 2.5f);
      }
      prev = q;
    }
  }
}

// Súper Saiyan por clave y forma de Another Road (las de personajes.toml).
bool superSaiyan(std::string_view clave, int forma) {
  if (clave == "gok") return forma >= 2;  // la 1 es el Kaioken
  if (clave == "ghl" || clave == "ghm" || clave == "ghf") return forma == 1 || forma == 2;  // la 3, potencial liberado
  if (clave == "vgt" || clave == "trx" || clave == "trf" || clave == "gtx" || clave == "vto") return forma >= 1;
  return clave == "ggt" || clave == "brl";
}

// Llama de la acometida: resplandor suave que se pinta detrás de la figura y se deshace en lenguas hacia
// los pies, como en Shin Budokai 2. Blanca y celeste; dorada, con la misma forma, en Súper Saiyan.
void Canvas::llama() const {
  constexpr int lenguas = 11, paso = 8, pasos = lenguas * paso, aros = 7, hilos = 9;
  const bool oro = superSaiyan(player->clave, player->forma_ar);
  const ImVec4 dentro = ImGui::ColorConvertU32ToFloat4(rgb(oro ? 0xfff6cf : 0xeef9ff)),
               fuera = ImGui::ColorConvertU32ToFloat4(rgb(oro ? 0xffc440 : 0x9fd6f6));
  auto tono = [&](float f, float a) {
    return ImGui::ColorConvertFloat4ToU32({dentro.x + (fuera.x - dentro.x) * f, dentro.y + (fuera.y - dentro.y) * f,
                                           dentro.z + (fuera.z - dentro.z) * f, a});
  };
  // La figura tumbada queda bajo el centro de la cámara: ocupa de 440 a 600.
  const P c = offset(centroPiloto(), 0, 68);
  const float roll = alabeoPiloto(), cr = std::cos(roll), sr = std::sin(roll);
  const float entrada = v.jugador_b3_clip == 1 ? std::min(1.f, v.tiempo_clip * 5) : 1.f;
  const P uv = ImGui::GetFontTexUvWhitePixel();
  auto vert = [&](float x, float y, C color) {
    x += 40 * roll * std::max(0.f, y / 170) * std::max(0.f, y / 170);  // la cola se abre en la curva
    d->PrimWriteVtx(px(offset(c, .82f * (x * cr - y * sr), .82f * (x * sr + y * cr))), uv, color);
  };
  auto tri3 = [&](unsigned a, unsigned b, unsigned e) {
    for (unsigned i : {a, b, e}) d->PrimWriteIdx(ImDrawIdx(i));
  };
  d->PrimReserve(pasos * (aros - 1) * 6 + hilos * 12, (pasos + 1) * aros + hilos * 5);
  unsigned base = d->_VtxCurrentIdx;
  for (int j = 0; j <= pasos; ++j) {
    const float g = tau * j / pasos, x = std::sin(g), y = -std::cos(g);  // empieza en la cabeza
    const float punta = std::pow(.5f - .5f * std::cos(tau * j / paso), 1.5f) *
                        (.68f + .32f * std::sin(11 * t + j % pasos / paso * 2.4f)) * (.55f + .45f * y);
    const float late = 1 + .03f * std::sin(9 * t + 3 * g);
    for (int k = 0; k < aros; ++k) {
      const float f = k / (aros - 1.f), q = punta * f * f;
      vert(x * (172 * f * late + 62 * q), y * ((y < 0 ? 178 : 160) * f * late + 84 * q),
           tono(f, .9f * std::pow(1 - f * f, .95f) * entrada));
      if (j < pasos && k + 1 < aros) {
        const unsigned a = base + aros * j + k;
        tri3(a, a + 1, a + aros + 1), tri3(a, a + aros + 1, a + aros);
      }
    }
  }
  base += aros * (pasos + 1);
  for (int i = 0; i < hilos; ++i) {  // hilos de la estela, bajo los pies
    const float f = phase(1.7f * t + .618f * i), x = 27.f * (i - (hilos - 1) / 2) + 6 * std::sin(5 * t + i), y = 84 + 62 * f;
    const float ancho = 21 - 7 * f, largo = 104 + 34 * std::sin(i * 2.4f);
    const C color = tono(i % 2 ? .35f : 1, .6f * std::sin(f * tau * .5f) * entrada), nada = fade(color, 0);
    vert(x * .85f, y - 46, nada), vert(x - ancho, y, nada), vert(x, y, color), vert(x + ancho, y, nada), vert(x * 1.45f, y + largo, nada);
    const unsigned a = base + 5 * i;
    tri3(a, a + 1, a + 2), tri3(a, a + 2, a + 3), tri3(a + 1, a + 4, a + 2), tri3(a + 2, a + 4, a + 3);
  }
}

// Curación en una ciudad: resplandor claro detrás del cuerpo del que saltan lenguas celestes hacia arriba.
void Canvas::auraCura(P c, float hh, float desfase) const {
  constexpr int lados = 30, puas = 15;
  const P uv = ImGui::GetFontTexUvWhitePixel();
  const C centro = fade(rgb(0xf4fcff), .8f), medio = fade(rgb(0xb4e6ff), .5f), nada = fade(rgb(0x7cc8ff), 0);
  auto vert = [&](float x, float y, C color) { d->PrimWriteVtx(px(offset(c, hh * x, hh * y)), uv, color); };
  auto tri3 = [&](unsigned a, unsigned b, unsigned e) {
    for (unsigned i : {a, b, e}) d->PrimWriteIdx(ImDrawIdx(i));
  };
  d->PrimReserve(lados * 9 + puas * 3, 1 + 2 * lados + 3 * puas);
  unsigned base = d->_VtxCurrentIdx;
  const float late = 1 + .05f * std::sin(13 * t + desfase);
  vert(0, 0, centro);
  for (int i = 0; i < lados; ++i) {
    const float g = tau * i / lados, x = std::cos(g) * late, y = std::sin(g) * late;
    vert(.68f * x, .8f * y, medio);
    vert(1.25f * x, 1.32f * y, nada);
    const unsigned a = base + 1 + 2 * i, b = base + 1 + 2 * ((i + 1) % lados);
    tri3(base, a, b), tri3(a, a + 1, b + 1), tri3(a, b + 1, b);
  }
  base += 1 + 2 * lados;
  for (int i = 0; i < puas; ++i) {
    // Cada lengua nace, se estira y muere a su ritmo; al renacer cambia de sitio.
    const float vida = 2.6f * t + .618f * i + desfase, f = phase(vida);
    const float azar = phase(.618f * std::floor(vida) + .37f * i);
    const float g = tau * (i + .8f * azar) / puas, x = std::cos(g), y = std::sin(g);
    const float cerca = .5f + .12f * f, lejos = .85f + (.55f + .3f * azar) * f, sube = .4f * f;
    const C color = fade(i % 3 ? rgb(0x9fdcff) : rgb(0xf4fcff), .95f * std::sin(tau * .5f * f));
    vert(cerca * x - .1f * y, cerca * y + .1f * x, color);
    vert(cerca * x + .1f * y, cerca * y - .1f * x, color);
    vert(lejos * x, lejos * y - sube, fade(color, 0));
    tri3(base + 3 * i, base + 3 * i + 1, base + 3 * i + 2);
  }
}

// Onda expansiva del choque. f va de 0 (pico) a 1 (disipada).
void Canvas::onda(float f) const {
  const P c{600, centroPiloto().y};
  constexpr S golpe[] = {S::map_clash_0, S::map_clash_1, S::map_clash_2, S::map_clash_3};
  for (int i = 0; i < 14; ++i) {
    const float a = tau * (i + .3f * std::sin(i * 2.4f)) / 14, r = 90 + 330 * f;
    line(radial(c, a, r, .7f), radial(c, a, r + 150 * (1 - f), .7f), fade(paper, .6f * (1 - f)), 2 + 5 * (1 - f));
  }
  for (int i = 0; i < 3; ++i) {
    const float k = std::clamp(f * 1.24f - .12f * i, 0.f, 1.f);
    if (k <= 0) continue;
    oval(c, 40 + 720 * (1 - (1 - k) * (1 - k)), .62f, fade(i ? gold : paper, .85f * (1 - k)), 4 + 24 * (1 - k));
  }
  icon(S::pickup_flash, c, 130 + 150 * f, fade(paper, 1 - f));
  icon(golpe[std::min(3, int(f * 4))], c, 96 + 60 * f, fade(paper, 1 - f));
}

bool Canvas::pilot() const {
  if (!player || campo.paneo > .05f) return false;
  const bool dash = player->volando_rapido;
  const P center = centroPiloto();
  // Sin malla visible, mantener el rumbo legible sin un retrato sobre la trayectoria.
  auto indicador = [&] {
    // Motivo en el registro, una vez por luchador: enseguida si no tiene arreglo, a los 8 s si es carga.
    static std::set<int> avisados;
    static int clave = -1;
    static float desde = 0;
    const int id = v.jugador_b3_id, forma = v.jugador_b3_forma, k = id * 64 + forma;
    if (k != clave || t < desde) clave = k, desde = t;
    const char* motivo = !GraficosDisponiblesAR()                                 ? "graficos no disponibles"
                         : id < 0                                                 ? "mod no instalado"
                         : !TieneBancoVuelo(id)                                   ? "sin banco de vuelo para ese id"
                         : id < kVueloMod && pasarela::nave::FidTrajeB3(id, 0, forma) < 0           ? "sin modelo en la lista de trajes"
                         : t - desde > 8 && pasarela::nave::AltoVueloAR(id, forma) <= 0
                             ? "malla o banco de vuelo sin cargar tras 8 s"
                         : t - desde > 8 ? "figura cargada pero sin triangulos visibles"
                                         : nullptr;
    if (motivo && avisados.insert(k).second)
      REXLOG_WARN("dbz3 another_road: piloto SIN FIGURA id={} forma={}: {}", id, forma, motivo);
    const C color = dash ? gold : cyan;
    for (int lado : {-1, 1}) {
      tri(offset(center, 0, -32), offset(center, lado * 33.f, 18), offset(center, 0, 7), ink);
      tri(offset(center, 0, -23), offset(center, lado * 23.f, 10), offset(center, 0, 0),
          lado < 0 ? paper : color);
    }
    if (!player->iniciales.empty()) label(offset(center, 0, 29), player->iniciales, 22, 68);
    return false;
  };
  if (v.jugador_b3_id < 0 || !GraficosDisponiblesAR()) return indicador();
  // Con el aspecto de Shin Budokai 2, la llama sustituye a chispas, estela, aros y capas del banco.
  const bool llamarada = dash && MapasSb2(), clasica = dash && !llamarada;
  if (llamarada) {
    llama();
    static int avisado = -1;
    if (std::exchange(avisado, v.jugador_b3_id) != v.jugador_b3_id)
      REXLOG_INFO("dbz3 another_road: llama de acometida id={}", v.jugador_b3_id);
  }
  if (clasica) {
    constexpr S chispas[] = {S::flight_spark_0, S::flight_spark_1, S::flight_spark_2, S::flight_spark_3};
    for (int i = 0; i < 6; ++i) {
      float f = phase(t * 1.8f + .17f * i);
      icon(chispas[int(f * 4)], offset(center, (i % 2 ? 1 : -1) * (48 + 44 * f), -60 + 170 * f), 13 + 9 * f,
           fade(paper, 1 - f));
    }
  }
  const float turn = std::remainder(v.jugador_giro - v.cam_yaw - tau * .5f, tau);
  const float roll = alabeoPiloto();
  // Secciones de la estela en el espacio del mapa, proyectadas con la cámara
  // del mundo. El alabeo desvía la cola hacia el exterior de la curva.
  if (clasica) {
    const float dx = std::sin(v.jugador_giro), dz = std::cos(v.jugador_giro);
    const float entrada = v.jugador_b3_clip == 1 ? std::min(1.f, v.tiempo_clip * 5) : 1.f;
    // La estela nace en los pies de la figura, no en el punto que la cámara sigue en el suelo.
    const Point base = cam.project(v.jugador_x, v.jugador_y, 91);
    const float baja = base ? center.y + 40 - base.p.y : 0;
    for (int lado : {-1, 1}) {
      Point prev{};
      for (int i = 0; i <= 12; ++i) {
        const float k = i / 12.f, atras = 70 * k * entrada;
        const float ancho = lado * (5 + 13 * k) + 32 * roll * k * k;
        auto q = cam.project(v.jugador_x - dx * atras + dz * ancho,
                             v.jugador_y - dz * atras - dx * ancho, 91 - k * 9);
        q.p.y += baja;
        if (q && prev) {
          const float peso = entrada * (1 - k);
          line(prev.p, q.p, fade(gold, peso * .52f), 2 + 11 * peso);
          line(prev.p, q.p, fade(paper, peso), 1 + 3 * peso);
        }
        prev = q;
      }
    }
  }
  const C aura = dash ? gold : cyan;
  const int actor = FichaVuelo(v.jugador_b3_id);
  const int banco = actor >= 0 && actor < 64 ? survivors::fxreal::kAuraB3[actor] : -1;
  bool pintada = false;
  for (int i = llamarada ? 0 : 3; i > 0; --i) oval(center, 57 + 9 * i + 3 * std::sin(7 * t), 1.54f, fade(aura, dash ? .095f : .035f));
  if (clasica) anillos(false);
  if (clasica && banco >= 0) {
    struct Banco {
      unsigned generacion = 0;
      bool leido = false, registrado = false;
      std::vector<CapaAura> capas;
    };
    static std::array<Banco, 64> cache;
    auto& fx = cache[actor];
    if (fx.generacion != GeneracionAR()) {
      fx = {};
      fx.generacion = GeneracionAR();
    }
    if (!fx.leido) {
      fx.capas = LeerAura(banco);
      fx.leido = true;
    }
    int lado = 1;
    for (const auto& c : fx.capas) {
      lado = -lado;
      const auto tex = st::Img(c.textura.c_str());
      if (!tex || !tex.tex || tex.tex == ImTextureID_Invalid) continue;
      pintada = true;
      // Estelas de 82150610: cabeza desplazada en el eje del vuelo y
      // dos semianchos perpendiculares. Escala de la figura del mapa.
      for (int i = 0; i < (c.estela ? 7 : 3); ++i) {
        const float f = phase(60 * t / c.vida + i * .618034f);
        const float x = lado * (25 + 6 * (i % 4) + f * 24), y = -42 + f * 158;
        auto punto = [&](float dx, float dy) {
          return px(offset(center, (x + dx) * std::cos(roll) - (y + dy) * std::sin(roll),
                           (x + dx) * std::sin(roll) + (y + dy) * std::cos(roll)));
        };
        float a = c.ancho * (c.estela ? 6 : 34), h = c.estela ? c.largo * 10 : a;
        float z = c.estela ? c.punta * 5 : a;
        d->AddImageQuad(tex.tex, punto(-a, -h), punto(a, -h), punto(z, h), punto(-z, h), c.uv0, {c.uv1.x, c.uv0.y},
                        c.uv1, {c.uv0.x, c.uv1.y}, fade(paper, std::sin(f * 3.141593f) * (c.estela ? .78f : .52f)));
      }
    }
    if (pintada && !fx.registrado) {
      REXLOG_INFO("dbz3 another_road: aura B3 id={} banco={} ACE=10 capas={}", actor, banco, fx.capas.size());
      fx.registrado = true;
    }
  }
  // Vista local del piloto. Componer cabeceo y alabeo en torno a la
  // cintura evita girar el paisaje o desplazar al personaje al virar.
  static ps2::Escena esc;
  esc.Empezar();
  const int id = v.jugador_b3_id, form = v.jugador_b3_forma;
  const int fid = trunks20::Figura(id, form);
  const float altura_vuelo = pasarela::nave::AltoVueloAR(id, form);
  const bool vuelo = altura_vuelo > 0;
  // Mientras se hornea el vuelo, mostrar el reposo del mismo piloto si esta listo.
  const float relative = vuelo ? altura_vuelo : pasarela::nave::AltoRelFiguraB3(id, form, fid);
  const float alto = 20 / std::max(.75f, relative);
  // Banco de vuelo 100..105. El índice local 5 corresponde al ACM 12.
  const int clip = vuelo ? 100 + std::clamp(v.jugador_b3_clip, 0, 5) : 0;
  const float k = std::clamp((v.tiempo_clip * 60 + 1) / 8, 0.f, 1.f);
  const float mezcla = k * k * (3 - 2 * k);
  const float tilt = cam.pitch + (dash ? .18f : .055f) +
                     (v.jugador_b3_clip == 3 ? -.13f : v.jugador_b3_clip == 1 ? .09f : 0.f) * (1 - mezcla);
  const float cp = std::cos(tilt), sp = std::sin(tilt), cr = std::cos(roll), sr = std::sin(roll);
  ps2::Camara view;
  view.ok = true;
  view.h = {s * (right - left) * .5f, s * 450};
  view.c = px(center);
  view.fov = .76f;
  view.m[0] = cr;
  view.m[4] = sr * cp;
  view.m[8] = -sr * sp;
  view.m[1] = -sr;
  view.m[5] = cr * cp;
  view.m[9] = -cr * sp;
  view.m[6] = sp;
  view.m[10] = cp;
  // Escala vertical sobre 900 unidades, independiente del ancho. Dejar
  // margen para las botas en picado antes de la primera barra (y = 604).
  // Con 12,8 la figura ocupa cerca del 26 % del alto en la cámara normal.
  const float escala = v.cam_modo == 0 ? 12.8f : v.cam_modo == 1 ? 10.8f : 9.6f;
  view.m[14] = -view.Foco() / (s * escala);
  view.m[15] = 1;
  // El desfase de la cámara sigue el giro del piloto.
  const float giro = v.refuerzo >= 0 ? .35f : tau * .5f + (vuelo ? .94f * std::sin(turn) : 0.f);  // quien llega, de cara
  const bool libre = MapasSb2() && vuelo && v.refuerzo < 0;
  float rumbo = giro;
  LuzNativa luzPiloto(REXCVAR_GET(dbz3_ar_figuras_nativas));
  if (libre) {
    // El clip 5 ya tumba al piloto. Subir el punto de vista local para
    // separar hombros, cadera y botas sin cabecear el mapa ni el radar.
    auto tendido = [](int c) { return c == 5 ? 1.f : c == 1 ? .35f : c == 2 ? .46f : 0.f; };
    const int fase = clip - 100;
    const float u = std::clamp(v.tiempo_clip / (fase == 3 ? kCuadrosFrenado / 60.f : .20f), 0.f, 1.f);
    const float vueloPlano = std::lerp(tendido(v.clip_anterior < 0 ? fase : v.clip_anterior),
                                       tendido(fase), u * u * (3 - 2 * u));
    const bool melena = id == 64 && form == 5;
    const float curva = std::clamp(roll / .25f, -1.f, 1.f);
    // Tres cuartos para la forma 5 de GTX. Conservar el lado del giro
    // y desvanecer el desplazamiento al mirar al piloto de frente.
    const float espalda = std::max(0.f, std::cos(turn));
    const float lateral = melena ? .46f * (1 - curva * curva) : 0.f;
    rumbo = tau * .5f + turn + espalda * (lateral - .39f * curva);
    const float picado = cam.pitch + vueloPlano * (melena ? .57f : .45f);
    OrientarVuelo(view, rumbo, picado, roll, fase, v.clip_anterior, v.tiempo_clip);
    // El dibujo se ancla al vértice más bajo. Recentrar al extender las
    // piernas hacia la cámara, sin variar la escala al mover el mando.
    view.c.y -= s * escala * vueloPlano * 3.1f;
    view.fov = .60f;
    view.m[14] = -view.Foco() / (s * escala * (1 + .095f * vueloPlano));
    const float azimut = -.86f + .28f * std::sin(v.cam_yaw) - .16f * curva;
    luzPiloto.luz.luz = {.8f * std::sin(azimut), .6f, .8f * std::cos(azimut)};
  }
  const ps2::V3 pos{0, -10, 0};
  if (relative > 0 &&
      pasarela::nave::DibujarFiguraB3En(&esc, view, id, form, pos, alto, rumbo, clip, vuelo ? v.tiempo_clip : t, fid,
                                       0.f, -1.f, vuelo ? v.clip_anterior : -1, v.tiempo_anterior, mezcla) &&
      esc.Cuantos()) {
    if (vuelo && clip == 105) {
      static int ultimo = -1;
      if (ultimo != id * 8 + form) {
        REXLOG_INFO("dbz3 another_road: animacion vuelo aplicada id={} clip={} forma={}", id, v.jugador_b3_clip, form);
        ultimo = id * 8 + form;
      }
    }
    contorno::Pintar(esc, d);
    if (esc.Pintados()) return vuelo;
  }
  return indicador();
}

// Centros visuales del radar. No se toca la proyección de destino, la IA ni el mundo.
struct EspacioRadar {
  P centro;
  float radio;
  struct Disco { P p; float r; };
  std::vector<Disco> usados;
  P situar(P ancla, float tam, float sentido = 0) {
    auto cabe = [&](P p) {
      if (std::hypot(p.x - centro.x, p.y - centro.y) + tam > radio) return false;
      for (const auto& d : usados)
        if (std::hypot(p.x - d.p.x, p.y - d.p.y) < tam + d.r + 2) return false;
      return true;
    };
    P p = ancla;
    if (!cabe(p)) {
      // Preferir lados opuestos para los dos contendientes. Desempate estable.
      bool libre = false;
      for (int k = 1; k <= 10 && !libre; ++k)
        for (int j = 0; j < 16; ++j) {
          P q = radial(ancla, sentido + tau * j / 16, 10.f * k);
          if (cabe(q)) { p = q; libre = true; break; }
        }
    }
    usados.push_back({p, tam});
    return p;
  }
};

void Canvas::minimap() const {
  const float r = std::min(187.f, (right - left) * .117f);
  const P center{right - r - 24, r + 23};
  dot(center, r + 9, ink);
  dot(center, r + 7, rgb(0xc4dcd6));
  dot(center, r + 3, rgb(0x153329));
  dot(center, r + 1.5f, rgb(0x50e85b));
  dot(center, r, rgb(0x073c20));
  dot(center, r * .93f, rgb(0x0b5024));
  // El mismo plano X/Z y escala para la topografía, el radar y sus iconos.
  const float scale = (r - 13) / (sb2::activo(*this) ? sb2::plano(sb2::mundo(*this).mapa).alcance : .64f * std::max(v.ancho, v.alto));
  const bool gira = sb2::activo(*this);
  if (gira) {
    // La costa sigue más allá de la zona de juego: el radar no se corta en los bordes.
    if (auto tex = sb2::radar(*this)) {
      dot(center, r, rgb(0x080d0a));
      for (int i = 0; i < 9; ++i) oval(center, r - 2.f - 4 * i, 1, fade(rgb(0x4fe043), .62f * (1 - i / 9.f) * (1 - i / 9.f)), 4.6f);
      auto uv = [&](P p) {
        const P w = sb2::deRadar(v.jugador_giro, {(p.x - center.x) / scale, (p.y - center.y) / scale});
        return P{.5f + (v.jugador_x + w.x) / (2 * sb2::alcanceRadar), .5f + (v.jugador_y + w.y) / (2 * sb2::alcanceRadar)};
      };
      for (int i = 0; i < 64; i++) {
        const P p = radial(center, tau * i / 64, r), q = radial(center, tau * (i + 1) / 64, r);
        d->AddImageQuad(tex, px(center), px(p), px(q), px(center), uv(center), uv(p), uv(q), uv(center));
      }
    }
  } else if (auto tex = TexturaAR(topografia())) {
    auto uv = [&](P p) {
      return P{std::clamp(.5f + (v.jugador_x + (p.x - center.x) / scale) / v.ancho, 0.f, 1.f),
               std::clamp(.5f + (v.jugador_y + (p.y - center.y) / scale) / v.alto, 0.f, 1.f)};
    };
    for (int i = 0; i < 48; i++) {
      P p = radial(center, tau * i / 48, r), q = radial(center, tau * (i + 1) / 48, r);
      d->AddImageQuad(tex, px(center), px(p), px(q), px(center), uv(center), uv(p), uv(q), uv(center),
                      fade(paper, .88f));
    }
  }
  for (int i = -5; i <= 5; ++i) {
    const float x = r * i / 6, y = std::sqrt(r * r - x * x);
    line(offset(center, x, -y), offset(center, x, y), fade(green, .35f), 1.6f);
    line(offset(center, -y, x), offset(center, y, x), fade(green, .35f), 1.6f);
  }
  oval(offset(center, 0, -r * .44f), r * .69f, .67f, fade(paper, .11f));
  if (v.radar_pulso > 0 && !icon(S::radar_ping, center, r * (1 - v.radar_pulso), fade(green, v.radar_pulso)))
    oval(center, r * (1 - std::clamp(v.radar_pulso, 0.f, 1.f)), 1, fade(green, v.radar_pulso), 3);
  auto map = [&](float x, float y) {
    float dx = (x - v.jugador_x) * scale, dy = (y - v.jugador_y) * scale;
    if (gira) {
      const P q = sb2::enRadar(v.jugador_giro, {dx, dy});
      dx = q.x, dy = q.y;
    }
    // Al girar, el borde deja sitio al icono mayor: si no, situar() lo apartaría de su dirección.
    const float tope = r - (gira ? 20 : 13), k = tope / std::max(tope, std::hypot(dx, dy));
    return offset(center, dx * k, dy * k);
  };
  EspacioRadar espacio{center, r, {{center, 24}}};
  for (auto& b : v.ciudades) {
    P p = espacio.situar(map(b.x, b.y), 14);
    if (icon(b.bajo_ataque || b.hp_pct <= 30 ? S::radar_ico_city_danger : S::radar_ico_city_ok, p, 14,
             b.destruida ? rgb(0x929292, 149) : IM_COL32_WHITE))
      continue;
    C c = b.destruida ? rgb(0x96a093) : b.bajo_ataque && std::sin(t * 9) > 0 ? red : gold;
    oval(p, 11, 1, c, 2);
    dot(p, 5, c);
  }
  for (auto& u : v.unidades) {
    if (!u.bando || !visible(u) || u.hp <= 0) continue;
    const P ancla = map(u.x, u.y);
    const auto indice = int(&u - v.unidades.data());
    const bool foco = indice == v.foco_aliado_idx || indice == v.foco_enemigo_idx;
    P p = espacio.situar(ancla, foco ? 19.f : 11.f, u.bando == 1 ? tau * .5f : 0.f);
    if (u.bando >= 2 && u.tiene_objetivo && !u.en_combate) {
      P q = map(u.objetivo_x, u.objetivo_y);
      float ang = std::atan2(q.y - p.y, q.x - p.x);
      line(p, q, fade(red, .77f), 2);
      tri(q, radial(q, ang + 2.65f, 10), radial(q, ang - 2.65f, 10), red);
    }
    if (v.foco_enemigo_idx >= 0 && size_t(v.foco_enemigo_idx) < v.unidades.size() &&
        &v.unidades[v.foco_enemigo_idx] == &u)
      icon(S::radar_ico_cursor, p, 19);
    if (v.foco_aliado_idx >= 0 && size_t(v.foco_aliado_idx) < v.unidades.size() &&
        &v.unidades[v.foco_aliado_idx] == &u)
      icon(S::radar_ico_cursor, p, 19);
    if (icon(u.bando == 1 ? S::radar_ico_ally : S::radar_ico_enemy, p, 11)) continue;
    C c = u.bando == 1 ? rgb(0x329dff) : red;
    dot(p, 10, fade(c, .28f));
    dot(p, 7, ink);
    dot(p, 5.5f, c);
    dot(offset(p, -1, -1), 2, fade(paper, .6f));
  }
  for (auto& b : v.bolas)
    if (b.descubierta && !b.recogida) {
      P p = espacio.situar(map(b.x, b.y), 13);
      if (icon(S::radar_ico_dball, p, 12)) continue;
      dot(p, 10 + 3 * std::sin(t * 8), fade(orange, .38f));
      dot(p, 6, orange);
      dot(p, 3, paper);
    }
  const float angle = gira ? -tau * .25f : -v.cam_yaw - tau * .25f;
  if (icon(S::radar_ico_player, center, 13)) {
    tri(radial(center, angle, 24), radial(center, angle - .5f, 14), radial(center, angle + .5f, 14), gold);
    return;
  }
  for (int i = 0; i < 2; ++i) {
    const float size = i ? 17 : 22;
    tri(radial(center, angle, size), radial(center, angle + 2.52f, size * .83f),
        radial(center, angle - 2.52f, size * .83f), i ? gold : paper);
  }
}

void Canvas::tactico() const {
  const P origen{26, 55};
  constexpr float lado = 704;
  auto punto = [&](float x, float z) {
    return offset(origen, lado * std::clamp(.5f + x / v.ancho, 0.f, 1.f),
                  lado * std::clamp(.5f + z / v.alto, 0.f, 1.f));
  };
  panel(offset(origen, -14, -14), lado + 28, lado + 28, green, rgb(0x07291e));
  if (const auto costa = sb2::activo(*this) ? sb2::radar(*this) : ImTextureID{}) {
    const float a = .5f - v.ancho / (4 * sb2::alcanceRadar), b = .5f - v.alto / (4 * sb2::alcanceRadar);
    d->AddImage(costa, px(origen), px(offset(origen, lado, lado)), {a, b}, {1 - a, 1 - b});
  } else if (!DibujarImagenAR(d, topografia(), px(origen), px(offset(origen, lado, lado)))) {
    for (int i = 1; i < 12; i++) {
      float k = lado * i / 12;
      line(offset(origen, k, 0), offset(origen, k, lado), fade(green, .35f));
      line(offset(origen, 0, k), offset(origen, lado, k), fade(green, .35f));
    }
  }
  sprite(S::tacmap_frame, offset(origen, -14, -14), lado + 28, lado + 28);
  auto marca = [&](S clave, P p, C color) {
    if (!icon(clave, p, 17)) dot(p, 9, color);
  };
  for (auto& u : v.unidades) {
    if (!visible(u) || u.hp <= 0) continue;
    P p = punto(u.x, u.y);
    if (u.bando >= 2 && u.tiene_objetivo) line(p, punto(u.objetivo_x, u.objetivo_y), red, 3);
    marca(!u.bando       ? S::radar_ico_player
          : u.bando == 1 ? S::radar_ico_ally
                         : S::radar_ico_enemy,
          p,
          !u.bando       ? gold
          : u.bando == 1 ? cyan
                         : red);
  }
  for (auto& b : v.bolas)
    if (b.descubierta && !b.recogida) marca(S::radar_ico_dball, punto(b.x, b.y), orange);
  for (auto& c : v.ciudades)
    marca(c.bajo_ataque || c.hp_pct <= 30 ? S::radar_ico_city_danger : S::radar_ico_city_ok, punto(c.x, c.y),
          c.destruida ? ink : gold);
  if (!v.ciudades.empty()) {
    const auto& c = v.ciudades[std::clamp(campo.cursor, 0, int(v.ciudades.size()) - 1)];
    P p = punto(c.x, c.y);
    if (!icon(S::tacmap_cursor, p, 36)) oval(p, 26, 1, paper, 3);
    if (!sprite(S::tacmap_tooltip, {806, 652}, 382, 140)) panel({806, 652}, 382, 140, green, ink);
    label({997, 692}, c.nombre, 32, 325);
    label({997, 734},
          std::to_string(c.hp_pct) + "%  " + std::to_string(int(c.hp)) + "/" + std::to_string(int(c.hp_max)), 30, 327,
          c.bajo_ataque ? red : cyan);
  }
  if (!sprite(S::tacmap_legend, {810, 40}, 377, 175)) panel({810, 40}, 377, 175, cyan, ink);
  constexpr S iconos[] = {S::radar_ico_player, S::radar_ico_ally, S::radar_ico_enemy, S::radar_ico_dball};
  const char *es[] = {"Piloto", "Aliado", "Rival", "Bola"}, *en[] = {"Player", "Ally", "Enemy", "Ball"};
  constexpr C colores[] = {gold, cyan, red, orange};
  for (int i = 0; i < 4; i++) {
    P q{839.f + 180 * (i % 2), 94.f + 62 * (i / 2)};
    marca(iconos[i], q, colores[i]);
    label(offset(q, 80, 0), v.espanol ? es[i] : en[i], 27, 112);
  }
}

#include "ojos_vuelo.inl"

void Canvas::senzu(P p, bool enemy) const {
  const auto& key = enemy ? v.clave_lider_enemigo : v.clave_lider_aliado;
  const int count = enemy ? v.senzu_enemigos : v.senzu_aliados;
  const float w = std::min(252.f, (right - left) * .178f);
  const float x = enemy ? p.x - w : p.x;
  const auto placa = enemy ? S::senzu_panel_enemy : S::senzu_panel_ally;
  const bool hueco = !rex::cvar::Query<bool>("dbz3_ar_ui_nativa") && sprite(placa, {x, p.y}, w, 108, 0);
  if (!hueco && !sprite(placa, {x, p.y}, w, 108)) {
    panel({x, p.y}, w, 108, rgb(0x94fff4), rgb(0x278c8b), 14);
    gradient({x + 8, p.y + 43}, {x + w - 8, p.y + 98}, rgb(0x8beadc), rgb(0x40b8b1));
    panel({x + 8, p.y + 5}, w - 16, 39, cyan, rgb(0x075546), 9);
  }
  const int forma = enemy ? v.forma_lider_enemigo : v.forma_lider_aliado;
  // La ventana del marco va de (20,10) a (285,58) en la pieza de 300 x 124.
  const float ancho = hueco ? 178.f : std::min(w * .59f, 141.f);
  const float margen = std::max(17.f, w * .095f), centro = hueco ? w * .42f : margen + ancho * .5f;
  const float cx = enemy ? x + w - centro : x + centro, u = w / 300;
  const P v0 = px({enemy ? x + 15 * u : x + 20 * u, p.y + 8}), v1 = px({enemy ? x + 280 * u : x + 285 * u, p.y + 51});
  const ImVec4 ventana(v0.x, v0.y, v1.x, v1.y);
  const bool cara = OjosVuelo(d, key, forma, px({cx, p.y + (hueco ? 29.5f : 25.f)}), ancho * s, enemy, hueco ? &ventana : nullptr);
  if (hueco) sprite(placa, {x, p.y}, w, 108);
  if (!cara) {
    const auto it = std::find_if(v.unidades.begin(), v.unidades.end(), [&](const auto& u) {
      return u.clave == key && u.forma_ar == forma && !u.nombre.empty();
    });
    const char* lado = enemy ? "Rival" : v.espanol ? "Aliado" : "Ally";
    label({x + w * .5f, p.y + 24}, it == v.unidades.end() ? lado : it->nombre, 22, w - 38);
  }
  // Semilla curva, con la hendidura y el brillo siguiendo la piel.
  const P bean{x + 43, p.y + 74};
  if (!icon(S::icon_senzu_bean, bean, 25)) {
    for (int i = 0; i < 4; ++i) {
      constexpr C shades[] = {ink, rgb(0x497e0c), rgb(0x88c520), rgb(0xb9ed37)};
      const float radius = 16.f - 3 * i;
      for (int k = -3; k <= 3; ++k) {
        const float f = k / 3.f;
        dot(offset(bean, 8 * f + 3 * (1 - f * f) - i, -12 * f - i), radius, shades[i]);
      }
    }
    oval(offset(bean, 2, -14), 6, 1.35f, fade(paper, .84f));
  }
  label({x + (w + 52) * .5f, p.y + 74}, (v.espanol ? "Semillas ×" : "Senzu ×") + std::to_string(count), 27, w - 77,
        paper);
}

void Canvas::battles() const {
  if (v.batallas_curso.empty()) return;
  int filas = std::min(3, int(v.batallas_curso.size()));
  float row = std::min(50.f, 114.f / filas), y = 819 - row * filas;
  float width = std::min(1540.f, right - left - 12);
  float izq = 600 - width * .5f;
  float start = izq + width * .18f, length = width * .64f;
  // Cada combate lleva su marco, con las dos caras detrás de las ventanas.
  const bool hueco = !rex::cvar::Query<bool>("dbz3_ar_ui_nativa") && sprite(S::battle_frame_1, {izq, y}, width, row, 0);
  for (int i = 0; i < filas; i++) {
    const auto& b = v.batallas_curso[i];
    const float mid = y + row * .5f;
    auto marco = [&] {
      if (!sprite(S::battle_frame_1, {izq, y}, width, row))
        panel({izq, y}, width, row, cyan, rgb(0x256e76, 236), 18);
    };
    if (!hueco) marco();
    bool cara[2];
    // Ventana del marco: de 40 a 261 en la pieza de 1920 de ancho.
    const float u = width / 1920, anchoCara = std::min({180.f, (row - 7) * 180 / 44, width * .155f});
    for (const bool enemy : {false, true}) {
      const float x = izq + width * (enemy ? .9215f : .0785f);
      const P v0 = px({x - 110 * u, y + 3}), v1 = px({x + 110 * u, y + row - 3});
      const ImVec4 ventana(v0.x, v0.y, v1.x, v1.y);
      const std::string& clave = enemy ? b.enemigo_clave : b.aliado_clave;
      if (enemy && !v.mostrar_hud_enemigos) {
        if (hueco) box(offset({x, y + 3}, -110 * u, 0), {x + 110 * u, y + row - 3}, rgb(0x0a5c3e));
        cara[1] = true;
        continue;
      }
      cara[enemy] = OjosVuelo(d, clave, enemy ? b.forma_enemigo : b.forma_aliado, px({x, mid}),
                              s * (hueco ? (row - 4) * 180 / 44 : anchoCara), enemy, hueco ? &ventana : nullptr);
    }
    if (hueco) marco();
    for (const bool enemy : {false, true})
      if (!cara[enemy])
        label({izq + width * (enemy ? .9215f : .0785f), mid}, enemy ? b.enemigo_nombre : b.aliado_nombre, row * .46f, width * .1f);
    const float balance = std::isfinite(b.balance) ? std::clamp(b.balance, 0.f, 1.f) : .5f;
    const float split = start + length * balance, end = start + length;
    const float h = row * .24f;
    box({start - 3, mid - h - 3}, {end + 3, mid + h + 3}, ink);
    if (!sprite(S::battle_fill_ally, {start, mid - h}, split - start, h * 2))
      gradient({start, mid - h}, {split, mid + h}, rgb(0x9ff5ff), rgb(0x137dda));
    if (!sprite(S::battle_fill_enemy, {split, mid - h}, end - split, h * 2))
      gradient({split, mid - h}, {end, mid + h}, rgb(0x9e2234), rgb(0x200f1c));
    line({split, y + 4}, {split, y + row - 4}, ink, 10);
    line({split, y + 4}, {split, y + row - 4}, red, 5);
    const float x = std::clamp(split, start + 114, end - 114);
    const float pulso = std::max(0.f, 1 - phase(v.reloj_anim * .8f + i * .29f) * 5);
    const float w = 105 + 7 * pulso, alto = row * (.36f + .045f * pulso);
    if (pulso > 0) oval({x, mid}, w, alto / w, fade(gold, .42f * pulso));
    sprite(S::battle_label, {x - w, mid - alto}, 2 * w, 2 * alto);
    label({x, mid}, v.espanol ? "Combate" : "Clash", std::min(39.f, row * .54f), 177, paper);
    if (b.sos && std::sin(t * 9) > -.25f) {
      float sos = x < 600 ? x + 168 : x - 168;
      sprite(S::badge_sos, {sos - 51, mid - 17}, 102, 34);
      label({sos, mid}, v.espanol ? "Ayuda" : "Help", std::min(26.f, row * .54f), 76, gold);
    }
    y += row;
  }
}
void Canvas::wheel() const {
  constexpr const char* names[] = {"Atacar", "Defender ciudad", "Patrullar", "Curarse", "Seguir"};
  constexpr const char* orders[] = {"Attack", "Defend city", "Patrol", "Heal", "Follow"};
  P center(600, 431);
  dot(center, 220, fade(ink, .85f));
  for (int i = 0; i < 5; i++) {
    bool selected = i == v.orden_sel;
    float angle = tau * (i / 5.f - .25f);
    C c = selected ? gold : cyan;
    for (int k = 0; k < 16; k++) {
      float l = angle + (k - 8) * .075f, r = l + .075f;
      d->AddQuadFilled(px(radial(center, l, 77)), px(radial(center, l, 211)), px(radial(center, r, 211)),
                       px(radial(center, r, 77)), selected ? rgb(0x9c501c) : rgb(0x12354e));
      line(radial(center, l, 211), radial(center, r, 211), c, selected ? 6 : 2);
    }
    P p = radial(center, angle, 144);
    const std::string nombre = v.espanol ? names[i] : orders[i];
    const auto corte = nombre.find(' ');
    label(offset(p, 0, corte == nombre.npos ? 15 : 9), nombre.substr(0, corte), 24, 116, selected ? gold : paper);
    if (corte != nombre.npos) label(offset(p, 0, 31), nombre.substr(corte + 1), 24, 116, selected ? gold : paper);
    P icon = offset(p, 0, -18);

    orderIcon(icon, i, c);
    if (selected) {
      auto q = radial(center, angle, 211);
      estilo_b3::UI{d, a.p0, s}.destello(q.x, q.y, 18, t);
    }
  }
  label(offset(center, 0, -10), v.espanol ? "Órdenes" : "Orders", 23, 126, gold);
  for (const auto& u : v.unidades)
    if (u.bando == 1 && u.id == v.aliado_objetivo_sel) label(offset(center, 0, 17), u.nombre, 18, 125);
}

void Canvas::clock() const {
  const int cs = int(std::round(std::clamp(v.tiempo_restante, 0.f, 999.99f) * 100));
  char digits[16];
  const int n = std::snprintf(digits, sizeof digits, "%03d:%02d", cs / 100, cs % 100);
  if (!sprite(S::timer_frame, {457, 15}, 286, 91)) panel({457, 15}, 286, 91, cyan, rgb(0x071f2e), 14);
  for (int i = 0; i < 13; ++i) line({470, 24 + 6.f * i}, {730, 24 + 6.f * i}, fade(cyan, .09f), 1);
  constexpr unsigned mask[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  const C lit = cs <= 3000 ? red : rgb(0xadf6ff);
  const float step = std::min(49.f, 254.f / (n - .5f));
  float x = 600 - step * (n - .5f) * .5f;
  for (int i = 0; i < n; ++i) {
    if (digits[i] == ':') {
      for (int j : {-1, 1}) dot({x + step * .25f, 60 + j * 13.f}, 5, lit);
      x += step * .5f;
      continue;
    }
    const unsigned bits = mask[digits[i] - '0'];
    const float lo = x + step * .16f, hi = x + step * .84f;
    const P joints[] = {{lo, 33}, {hi, 33}, {hi, 60}, {hi, 87}, {lo, 87}, {lo, 60}, {lo, 33}, {hi, 60}};
    for (int bit = 0; bit < 7; ++bit) {
      const P p = joints[bit == 6 ? 5 : bit], q = joints[bit + 1];
      const C color = (bits & (1u << bit)) ? lit : fade(cyan, .08f);
      line(p, q, color, step * .19f);
      if (bits & (1u << bit)) line(offset(p, 0, -2), offset(q, 0, -2), fade(paper, .56f), 1.5f);
    }
    x += step;
  }
}

void Canvas::hud() const {
  const float w = std::min(356.f, (right - left) * .25f);
  float y = 14;
  if (!v.ciudades.empty()) {
    if (!sprite(v.alerta_ciudad ? S::alert_header_crit : S::alert_header_ok, {left + 4, y}, w - 4, 50))
      panel({left + 4, y}, w - 4, 50, gold, ink);
    label({left + w * .5f, y + 25}, v.alerta_ciudad ? (v.espanol ? "En peligro" : "In danger")
                                                    : (v.espanol ? "Ciudades" : "Cities"), 32, w * .65f, paper);
    y += 54;
  }
  const float h = std::min(72.f, 349.f / std::max<size_t>(1, v.ciudades.size()));
  for (auto& b : v.ciudades) {
    const int pct = b.destruida ? 0 : std::clamp(b.hp_pct, 0, 100);
    const C rim = b.bajo_ataque ? red : rgb(0x80afa7);
    if (!sprite(b.destruida                  ? S::alert_row_dead
                : b.bajo_ataque || pct <= 30 ? S::alert_row_crit
                                             : S::alert_row_ok,
                {left + 4, y}, w - 4, h - 2))
      panel({left + 4, y}, w - 4, h - 2, rim, rgb(0x12283b, 239), 12);
    label({left + w * .35f, y + h * .34f}, b.nombre, h * .49f, w * .55f);
    label({left + w * .81f, y + h * .56f}, std::to_string(pct) + "%", h * .48f, w * .29f);
    bar({left + 19, y + h * .66f}, w * .57f, h * .16f, pct * .01f, red);
    y += h;
  }
  if (v.tiempo_max > 0) clock();
  if (v.medidor_buu >= 0) {
    panel({462, yBuu()}, 276, 39, purple, ink);
    label({501, yBuu() + 18}, "BUU", 22, 53, purple);
    bar({534, yBuu() + 12}, 188, 14, ratio(v.medidor_buu, v.medidor_buu_max), purple, 10);
  }
  minimap();
  senzu({left + 24, 594}, false);
  if (v.mostrar_hud_enemigos) senzu({right - 24, 594}, true);
  if (!v.bolas.empty()) {
    const float step = std::min(70.f, (right - left) * .05f);
    if (!sprite(S::dball_tray_frame, {600 - step * 4, 636}, step * 8, 70))
      panel({600 - step * 4, 636}, step * 8, 70, rgb(0xadf666), rgb(0x24592e), 32);
    bool collected[7] = {};
    for (auto& b : v.bolas)
      if (b.recogida && b.estrellas >= 1 && b.estrellas <= 7) collected[b.estrellas - 1] = true;
    constexpr S on[] = {S::dball_on_1, S::dball_on_2, S::dball_on_3, S::dball_on_4,
                        S::dball_on_5, S::dball_on_6, S::dball_on_7};
    constexpr S off[] = {S::dball_off_1, S::dball_off_2, S::dball_off_3, S::dball_off_4,
                         S::dball_off_5, S::dball_off_6, S::dball_off_7};
    for (int i = 0; i < 7; i++) {
      P p{600 + (i - 3) * step, 671};
      const float radio = step * .4f;
      if (i == 0 && collected[i] && chrome::Dibujar(d, chrome::Pieza::Esfera, px(offset(p, -radio, -radio)),
                                                     px(offset(p, radio, radio)))) continue;
      if (!icon(collected[i] ? on[i] : off[i], p, step * .42f, collected[i] ? IM_COL32_WHITE : fade(paper, .64f))) {
        ball(p, i + 1, step * .42f);
        if (!collected[i]) dot(p, step * .43f, fade(ink, .65f));
      }
    }
  }
  const int libres = aliadosLibres();
  int i = 0;
  for (const auto& u : v.unidades) {
    if (i == libres) break;
    if (u.bando != 1 || u.en_combate || u.hp <= 0) continue;
    const auto placa = ficha(y, libres, i++);
    const float x = placa.x, row = placa.y, alto = placa.h, ancho = placa.w;
    // Usar el marco azul de las ciudades y la cara que ya resolvió la vista
    // con forma y traje. El busto de diálogo empezaba con pelo, sin ojos.
    if (!sprite(S::alert_row_ok, {x, row}, ancho, alto))
      panel({x, row}, ancho, alto, cyan, rgb(0x12283b, 239), 12);
    const float lado = std::min(alto - 12, ancho * .32f);
    const P p{x + 18, row + (alto - lado) * .5f};
    panel(offset(p, -2, -2), lado + 4, lado + 4, cyan, ink, 5);
    const auto& cara = u.retrato;
    if (cara && cara.w > 0 && cara.h > 0) {
      const float k = lado / std::max(cara.w, cara.h);
      const P q = offset(p, (lado - cara.w * k) * .5f, (lado - cara.h * k) * .5f);
      d->AddImage(cara.tex, px(q), px(offset(q, cara.w * k, cara.h * k)), cara.uv0, cara.uv1);
    } else {
      label(offset(p, lado * .5f, lado * .5f), u.iniciales.empty() ? "?" : u.iniciales, lado * .42f, lado - 4, cyan);
    }
    const float inicio = p.x + lado + 13, largo = x + ancho - 25 - inicio;
    label({inicio + largo * .5f, row + alto * .33f}, u.nombre, std::min(36.f, alto * .46f), largo);
    bar({inicio, row + alto * .61f}, largo, alto * .18f, ratio(u.hp, u.hp_max), cyan);
  }
  battles();
  if (!v.mostrar_ayuda) return;
  box({left - 74, 820}, {right + 74, 900}, fade(ink, .86f));
  line({left, 820}, {right, 820}, fade(cyan, .68f), 2);
  // Dos filas fijas. Medir con los mismos glifos y fuente que HelpLine,
  // incluido el mando elegido. Ninguna acción entra o sale por los bordes.
  using Fila = std::vector<std::pair<const char*, const char*>>;
  static const Fila ayuda[] = {
      {{"PAD", "Volar"}, {"RS", "Girar cámara"}, {"A", "Impulso"}, {"X", "Dar semilla"}, {"Y", "Radar"}, {"LB", "Órdenes"}},
      {{"RB", "Distancia"}, {"LT", "Cambiar aliado"}, {"RT", "Cambiar rival"}, {"BACK", "Ver rivales"}, {"R3", "Interfaz"}, {"START", "Pausa"}}};
  static const Fila help[] = {
      {{"PAD", "Fly"}, {"RS", "Turn camera"}, {"A", "Dash"}, {"X", "Give bean"}, {"Y", "Radar"}, {"LB", "Orders"}},
      {{"RB", "Camera range"}, {"LT", "Switch ally"}, {"RT", "Switch enemy"}, {"BACK", "Show enemies"}, {"R3", "HUD"}, {"START", "Pause"}}};
  const auto& mandos = v.espanol ? ayuda : help;
  auto* font = dbz3::launcher::ui::GetFonts().menu ? dbz3::launcher::ui::GetFonts().menu : ImGui::GetFont();
  const float espacio = (right - left - 40) * s;
  float alto = 35 * s;
  for (const auto& fila : mandos) {
    for (int intento = 0; intento < 4; ++intento) {
      float total = -.8f * alto;
      for (const auto& [b, texto] : fila)
        total += st::Glyph(nullptr, b, {}, alto) + alto + font->CalcTextSizeA(.62f * alto, FLT_MAX, 0, texto).x;
      if (total <= espacio) break;
      alto *= .99f * espacio / total;
    }
  }
  for (int fila = 0; fila < 2; ++fila)
    st::HelpLine(d, px({(left + right) * .5f, 841.f + 38 * fila}), alto, mandos[fila]);
  if (v.pausa) label({600, 181}, v.espanol ? "Pausa" : "Pause", 34, 205, gold);
}

}  // namespace

ImTextureID CaraHud(const std::string& clave, int forma) {
  return CaraVuelo(clave, forma);
}

static bool FiguraEnPlano(ImDrawList* dl, ImVec2 p0, ImVec2 p1, int id, int forma, float edad, bool portada,
                          int lado) {
  if (!dl || !GraficosDisponiblesAR() || id < 0 || (id >= 44 && id != kVueloChaqueta && !(lado && id == 64)) ||
      p1.x <= p0.x || p1.y <= p0.y) return false;
  // Una figura completa puede rebasar los 65535 vértices de una lista sin VtxOffset.
  if (sizeof(ImDrawIdx) == 2 && !(dl->Flags & ImDrawListFlags_AllowVtxOffset)) return false;
  // El diálogo ocurre en vuelo. Su reposo es el clip 0 del banco de vuelo,
  // también en formas que carecen de marcha en el catálogo de Tactics.
  const bool enVuelo = lado && TieneBancoVuelo(id);
  const float relativa = enVuelo ? pasarela::nave::AltoVueloAR(id, forma)
                                : pasarela::nave::AltoRelFiguraB3(id, forma, trunks20::Figura(id, forma));
  if (!(relativa > 0)) return false;
  static ps2::Escena escena;
  escena.Empezar();
  ps2::Camara cam;
  cam.ok = true;
  // En diálogo el borde inferior cae tras la caja de texto. El cuerpo 34
  // necesita más espacio a los lados para conservar la silueta de los brazos.
  const float plano = lado ? (id == 34 ? .91f : 1.13f) : .5f;
  cam.h = {(p1.x - p0.x) * .5f, (p1.y - p0.y) * plano};
  cam.c = {p0.x + cam.h.x, p0.y + cam.h.y};
  cam.fov = lado ? .26f : .48f;
  cam.m[0] = cam.m[5] = cam.m[10] = cam.m[15] = 1;
  cam.m[14] = -cam.Foco() * 11.6f / cam.h.y;
  if (lado) {
    // Mirar a la altura de los ojos evita el contrapicado desde la cintura.
    // Compensar el desplazamiento del eje óptico conserva el aire sobre el pelo.
    cam.m[13] = -7.f;
    cam.c.y += cam.m[13] * cam.h.y / 11.6f - cam.h.y * .035f;
  }
  const float t = std::max(0.f, edad);
  const bool entrada = portada && t < 1.65f;
  const float giro = lado ? lado * .48f + .035f * std::sin(t * 1.4f)
                          : (portada ? -.33f : .31f) + .065f * std::sin(t * 1.4f);
  // 7 es la victoria del banco normal. Transición a espera al terminar la presentación.
  const float mezcla = std::clamp((t - 1.65f) / .24f, .001f, 1.f);
  if (!pasarela::nave::DibujarFiguraB3En(&escena, cam, id, forma, {0, -10, 0}, 20 / relativa,
        giro, entrada ? 7 : (enVuelo ? 100 : 0), entrada ? t : std::max(0.f, t - (portada ? 1.65f : 0.f)),
        trunks20::Figura(id, forma), entrada ? 1.65f : 0.f, -1.f, portada && !entrada ? 7 : -1, 1.65f, mezcla)) return false;
  dl->PushClipRect(p0, p1, true);
  contorno::Pintar(escena, dl);
  dl->PopClipRect();
  if (lado && escena.Pintados()) {
    static std::set<std::pair<int, int>> vistos;
    if (vistos.emplace(id, forma).second)
      REXLOG_INFO("dbz3 another_road: modelo dialogo id={} forma={} clip={} tris={}",
                  id, forma, enVuelo ? 100 : 0, escena.Pintados());
  }
  return escena.Pintados() != 0;
}

void PrecargarFigura(int id, int forma) {
  if (GraficosDisponiblesAR() && id >= 0 && (id < 44 || id == kVueloChaqueta))
    pasarela::nave::AltoRelFiguraB3(id, forma, trunks20::Figura(id, forma));
}

bool FiguraMenu(ImDrawList* dl, ImVec2 p0, ImVec2 p1, int id, int forma, float edad, bool portada) {
  // Los menús van antes que el vuelo: las texturas del mapa se adelantan aquí, en segundo plano.
  if (MapasSb2()) sb2::pixeles(sb2::kAtlas);
  return FiguraEnPlano(dl, p0, p1, id, forma, edad, portada, 0);
}

bool DibujarMapaTactico(const ImGuiIO& io, ImDrawList* dl, const MapaVista& vista, float tiempo_s,
                        const EstadoCampo& estado) {
  if (!dl || vista.ancho <= 0 || vista.alto <= 0) return false;
  const auto im = st::ImagenFondo(io);
  const auto a = st::GameArea(io);
  if (a.s <= 0) return false;
  const UnidadVista* active = nullptr;
  for (auto& u : vista.unidades)
    if (u.bando == 0) {
      active = &u;
      break;
    }
  // El vuelo de campo abierto es siempre de día. El clima de la misión sigue mandando en sus combates.
  EstadoCampo campo = estado;
  if (MapasSb2() && int(vista.bioma) <= int(BiomaMapa::NamekVerde)) campo.oscuro = campo.ocaso = false;
  Canvas g{dl,
           a,
           vista,
           a.s,
           vista.pausa ? vista.reloj_anim : tiempo_s,
           (im.p0.x - a.p0.x) / a.s,
           (im.p1.x - a.p0.x) / a.s,
           active,
           Camera(vista),
           campo};

  const int material = vista.bioma == BiomaMapa::NamekVerde && vista.mapa_fisico >= 4
                           ? vista.mapa_fisico : int(vista.bioma);
  const auto biome = std::to_string(std::clamp(material, 0, 6));
  g.cap = TexturaAR("suelo_" + biome);
  g.cliff = TexturaAR("corte_" + biome);
  g.espuma = TexturaAR("orilla_espuma");

  // El SDK admite listas con y sin VtxOffset. En 16 bits aislar la figura
  // del mundo y del HUD para que Pintar pueda repartir sus propias tandas.
  const bool split = sizeof(ImDrawIdx) == 2;
  // Las listas de terreno cambian de número al rotar. ImGui conserva el orden
  // de las ventanas raíz, así que las tandas nuevas deben ser hijas del mundo:
  // una tanda tardía de edificios nunca debe aparecer por encima del piloto.
  constexpr auto flagsCapa = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (split) {
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("##ar_mundo", nullptr, flagsCapa);
  }
  auto layer = [&](const char* name, auto draw) {
    if (name) {
      ImGui::SetCursorScreenPos({0, 0});
      ImGui::BeginChild(name, io.DisplaySize, ImGuiChildFlags_None, flagsCapa);
      g.d = ImGui::GetWindowDrawList();
    } else
      g.d = dl;
    // Las ventanas auxiliares tienen un margen interior de ImGui. Solo
    // conservar el recorte anterior si pertenece a la lista del llamador.
    g.d->PushClipRect(im.p0, im.p1, name == nullptr);
    draw();
    g.d->PopClipRect();
    if (name) ImGui::EndChild();
  };
  layer(split ? "##ar_fondo" : nullptr, [&] {
    const auto flags = g.d->Flags;
    g.d->Flags &= ~(ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AntiAliasedLines);
    g.background(im);
    g.d->Flags = flags;
  });
  size_t next = 0;
  do {
    const std::string name = "##ar_terreno_" + std::to_string(next);
    layer(split ? name.c_str() : nullptr, [&] {
      const auto flags = g.d->Flags;
      g.d->Flags &= ~(ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AntiAliasedLines);
      next = g.terrain(next);
      g.d->Flags = flags;
    });
  } while (next);
  // La greca opaca ocupa 67 px a 900p. Mantener el terreno hasta el borde.
  if (st::Borders()) {
    g.left += 74;
    g.right -= 74;
  }
  // El terreno ya lleva el velo nocturno. No oscurecer dos veces las costas y las aldeas.
  const bool choque = estado.choque >= 0 && active;
  const auto figuras = choque ? std::vector<FiguraVuelo>{} : g.models();
  layer(split ? "##ar_vuelo" : nullptr, [&] {
#if DBZ3_MAPAS_SB2
    if (!choque && active && campo.paneo <= .05f && vista.refuerzo < 0 && sb2::activo(g)) {
      const auto& mundo = sb2::mundo(g);
      auto sombra = [&](float x, float z, float altura) {
        const float costa = mundo.campo(x, z);
        const float piso = costa > 0 ? sb2::cota : 0.f;
        const Point pie = g.cam.project(x, z, piso);
        if (!g.onScreen(pie, 45)) return;
        // Desvanecer al cruzar el cantil entre cubierta y agua.
        const float luz = std::clamp(std::abs(costa) / 18.f, 0.f, 1.f) *
                          std::clamp(65.f / std::max(1.f, altura - piso), .3f, 1.f);
        const float r = std::clamp(10.f * pie.k, 3.f, 44.f);
        const float razon = std::clamp(g.cam.sp + (pie.p.y - Camera::centroY) / g.cam.focal, .12f, .8f);
        g.oval(pie.p, r, razon, fade(ink, .10f * luz));
        g.oval(pie.p, r * .72f, razon, fade(ink, .13f * luz));
      };
      if (vista.jugador_b3_id >= 0 && GraficosDisponiblesAR() &&
          pasarela::nave::AltoVueloAR(vista.jugador_b3_id, vista.jugador_b3_forma) > 0)
        sombra(vista.jugador_x, vista.jugador_y, 91 + g.elevacionPiloto());
      for (const auto& f : figuras)
        if (f.vuelo && !f.u->en_combate && f.u->despido < 0) sombra(f.u->x, f.u->y, 82);
    }
#endif
    g.markers(figuras);
    for (const auto& f : figuras) g.estelaDespido(f);
    for (const auto& f : figuras)
      if (f.u->curando) g.auraCura(f.q.p, f.hh, float(f.u->id));
  });
  const bool nativas = REXCVAR_GET(dbz3_ar_figuras_nativas);
  static std::map<int, AnimFigura> animaciones;  // por plaza: tantas como unidades tiene la misión
  for (size_t i = 0; i < figuras.size(); ++i) {
    const auto& f = figuras[i];
    const auto& u = *f.u;
    AnimFigura* anim = nullptr;
    if (nativas) {
      anim = &animaciones[u.id];
      const int modelo = u.b3_id * 64 + u.b3_forma;
      const bool mueve = !u.en_combate && u.despido < 0 && std::hypot(u.vx, u.vy) > 1e-3f;
      // En combate se encaran (el aliado va a la izquierda). Parados conservan su rumbo.
      // Despedido, mira a quien le ha golpeado mientras se aleja de espaldas.
      const float rumbo = u.despido >= 0            ? std::atan2(-u.despido_x, -u.despido_y)
                          : u.en_combate            ? vista.cam_yaw + (u.bando == 1 ? 1.2f : -1.2f)
                          : mueve                   ? std::atan2(u.vx, u.vy)
                          : anim->modelo == modelo  ? anim->rumbo
                                                    : vista.cam_yaw + .35f;
      anim->avanzar(modelo, g.t, mueve, u.volando_rapido, rumbo);
    }
    const std::string name = "##ar_figura_" + std::to_string(i);
    layer(split ? name.c_str() : nullptr, [&] {
      const float giro = anim ? anim->rumbo - vista.cam_yaw
                         : std::hypot(u.vx, u.vy) > 1.f ? std::atan2(u.vx, u.vy) - vista.cam_yaw : .35f;
      const float hw = f.hh * .8f;
      if (!FiguraMapa(g.d, g.px(offset(f.q.p, -hw, -f.hh)), g.px(offset(f.q.p, hw, f.hh)), f,
                      g.t + .37f * u.id, giro, anim, g.cam.pitch + .055f) && vista.mostrar_hud_completo &&
          (!active || !g.zonaPiloto().cruza({f.q.p.x - 21, f.q.p.y - 21, f.q.p.x + 21, f.q.p.y + 21})))
        g.portrait(f.q.p, 17, u.retrato, u.bando == 1 ? cyan : u.bando == 3 ? purple : red, u.iniciales);
    });
  }
  bool piloto_animado = false;
  if (choque) {
    const float junta = std::clamp(estado.choque / kChoquePico, 0.f, 1.f);
    const float tras = std::clamp((estado.choque - kChoquePico) / (kChoqueS - kChoquePico), 0.f, 1.f);
    const float lado = std::lerp(430.f, 104.f, junta * junta) + 62 * (1 - (1 - tras) * (1 - tras));
    if (junta >= 1) layer(split ? "##ar_choque_onda" : nullptr, [&] { g.onda(tras); });
    UnidadVista yo = *active;
    yo.b3_id = vista.jugador_b3_id;
    yo.b3_forma = vista.jugador_b3_forma;
    const bool hay = estado.rival >= 0 && size_t(estado.rival) < vista.unidades.size();
    const UnidadVista* dos[] = {&yo, hay ? &vista.unidades[estado.rival] : nullptr};
    static AnimFigura anim[2];
    for (int i = 0; i < 2; ++i) {
      if (!dos[i]) continue;
      const auto& u = *dos[i];
      const P p{600 + (i ? lado : -lado), g.centroPiloto().y};
      FiguraVuelo f{&u, {}, 134.f, u.b3_id >= 0 && GraficosDisponiblesAR()
                                      ? pasarela::nave::AltoVueloAR(u.b3_id, u.b3_forma) : 0.f};
      f.vuelo = f.relativa > 0;
      anim[i].avanzar(u.b3_id * 64 + u.b3_forma, g.t, junta < 1, true, i ? -1.2f : 1.2f);
      layer(split ? (i ? "##ar_choque_rival" : "##ar_choque_piloto") : nullptr, [&] {
        const float hw = f.hh * .8f;
        const bool ok = FiguraMapa(g.d, g.px(offset(p, -hw, -f.hh)), g.px(offset(p, hw, f.hh)), f, g.t,
                                   anim[i].rumbo, nativas ? &anim[i] : nullptr, .055f);
        if (!ok) g.portrait(p, 74, u.retrato, i ? red : cyan, u.iniciales);
        if (!i) piloto_animado = ok;
      });
    }
  } else layer(split ? "##ar_piloto" : nullptr, [&] {
    if (active && active->curando) g.auraCura(g.centroPiloto(), 125, 0);
    heroe::tandas::Preparar(g.d);
    piloto_animado = g.pilot();
  });
  if (split) {
    ImGui::End();
    ImGui::PopStyleVar();
  }
  layer(nullptr, [&] {
    if (piloto_animado && !choque && active->volando_rapido && !MapasSb2()) g.anillos(true);
    if (vista.mostrar_hud_completo) {
      if (active) {
        const float x = g.centroPiloto().x;
        g.bar({x - 84, 604}, 168, 9, ratio(active->hp, active->hp_max), green);
        g.bar({x - 84, 620}, 168, 9, ratio(active->ki, active->ki_max), rgb(0x429dfa));
      }
      g.hud();
    }
    if (estado.mapa_pausa) {
      g.box({g.left - 74, 0}, {g.right + 74, 900}, fade(ink, .62f));
      // 4:3 con bordes dorados: el mapa táctico (12..1188) no cabe entre las grecas y se encoge
      // desde el centro. En los demás encuadres k = 1.
      const float k = std::min(1.f, (g.right - g.left) / 1184);
      auto m = g;
      m.a.p0 = {g.a.p0.x + 600 * g.a.s * (1 - k), g.a.p0.y + 450 * g.a.s * (1 - k)};
      m.a.s *= k;
      m.s *= k;
      m.tactico();
    }
    if (vista.mostrar_hud_completo && !vista.aviso_comlink.empty()) {
      const auto aviso = g.zonaAviso();
      const float x = aviso.x0, w = aviso.x1 - x, texto = x + (w + 86) * .5f;
      g.panel({x, 431}, w, 126, cyan, fade(ink, .92f));
      g.portrait({x + 51, 500}, 34, vista.aviso_retrato, cyan, vista.aviso_retrato.iniciales);
      g.label({texto, 453}, vista.aviso_hablante, 24, w - 125, cyan);
      g.label({texto, 506}, vista.aviso_comlink, 30, w - 125, paper, 77);
    }
    if (vista.orden_rueda_abierta) g.wheel();
  });
  return piloto_animado;
}
}  // namespace dbz3::another_road::render
