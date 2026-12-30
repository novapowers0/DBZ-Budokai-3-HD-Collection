// SPDX-License-Identifier: MIT
#include "retratos.h"

#include "puente_b3.h"
#include "ui.h"
#include "mapa_render.h"
#include "trunks20.h"
#include "chrome_afs.h"
#include "../ingame/game_style.h"
#include "../ingame/native_ui.h"
#include "../mods.h"
#include <rex/logging.h>
#include "../launcher/launcher_state.h"
#include "../launcher/settings.h"
#include "../region.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <rex/ui/image_decode.h>
#include <rex/ui/immediate_drawer.h>
#include <toml++/toml.hpp>
#include <string>
#include <string_view>
#include "texturas_ar.inc"

namespace dbz3::another_road::chrome {
bool Dibujar(ImDrawList* dl, Pieza pieza, ImVec2 p0, ImVec2 p1, ImU32 tint) {
  if (!dl || !sesion.drawer || size_t(pieza) >= piezas.size() || p1.x <= p0.x || p1.y <= p0.y) return false;
  const auto& f = piezas[size_t(pieza)];
  const bool eu = settings::Region() == "eu";
  const std::string clave = (eu ? "ar:eu:" : "ar:us:") + std::to_string(int(pieza));
  auto* tex = recurso(clave, [&] {
    const auto root = HostDataRoot();
    ImagenCPU im;
    if (root.empty()) return im;
    auto bytes = ingame::native_ui::LeerEntrada(root / (eu ? "eu" : "us") / Archivo(f, eu), f.entrada);
    const auto dds = Localizar(bytes, f);
    if (dds.empty() || !ingame::native_ui::DecodificarDds(dds, im) || im.w != f.w || im.h != f.h) return ImagenCPU{};
    return im;
  });
  if (!tex) return false;
  dl->AddImage(reinterpret_cast<ImTextureID>(tex), p0, p1, {float(f.x) / f.w, float(f.y) / f.h},
               {float(f.x + f.ancho) / f.w, float(f.y + f.alto) / f.h}, tint);
  return true;
}
}  // namespace dbz3::another_road::chrome

namespace dbz3::another_road::retratos {
namespace {
struct Emblema {
  std::string_view clave;
  const char* iniciales;
  ImU32 color;
  const char* icono = nullptr;
};

constexpr Emblema kEmblemas[] = {
    {"gok", "G", IM_COL32(241, 116, 28, 255)},
    {"ghl", "GN", IM_COL32(209, 94, 24, 255)},
    {"ghm", "GJ", IM_COL32(125, 75, 181, 255)},
    {"ghf", "GF", IM_COL32(220, 125, 43, 255)},
    {"trf", "TF", IM_COL32(95, 116, 205, 255)},
    {"trx", "T", IM_COL32(108, 72, 179, 255)},
    {"vgt", "V", IM_COL32(39, 86, 185, 255)},
    {"pic", "P", IM_COL32(62, 150, 65, 255)},
    {"kll", "K", IM_COL32(221, 100, 31, 255)},
    {"18g", "18", IM_COL32(64, 133, 188, 255)},
    {"cel", "C", IM_COL32(88, 153, 43, 255)},
    {"frz", "F", IM_COL32(155, 88, 188, 255)},
    {"coo", "CO", IM_COL32(82, 61, 157, 255)},
    {"brl", "BR", IM_COL32(127, 174, 35, 255)},
    {"bum", "MB", IM_COL32(191, 71, 115, 255)},
    {"bus", "SB", IM_COL32(215, 54, 114, 255)},
    {"bul", "KB", IM_COL32(227, 120, 166, 255)},
    {"dbr", "D", IM_COL32(182, 53, 56, 255)},
    {"bdk", "B", IM_COL32(56, 124, 92, 255)},
    {"gtx", "GT", IM_COL32(71, 163, 183, 255)},
    {"vto", "VT", IM_COL32(50, 81, 169, 255)},
    {"ggt", "GG", IM_COL32(194, 62, 35, 255)},
    {"jnb", "J", IM_COL32(167, 47, 82, 255)},
    {"pkh", "PK", IM_COL32(54, 146, 111, 255)},
    {"bab", "BA", IM_COL32(122, 91, 48, 255)},
    {"ciudad", "CD", IM_COL32(49, 141, 197, 255), "another_road/ciudad"},
    {"bola_dragon", "DB", IM_COL32(247, 147, 22, 255), "bola_estrella"},
    {"capsula", "CP", IM_COL32(43, 173, 167, 255), "edit_capsula"},
    {"aliado", "+", IM_COL32(49, 172, 87, 255), "another_road/aliado"},
    {"enemigo", "!", IM_COL32(208, 54, 47, 255), "another_road/enemigo"},
    {"jefe", "JF", IM_COL32(151, 54, 164, 255), "another_road/jefe"},
};
}  // namespace

Retrato Obtener(const char* clave, const Variante& v) {
  if (!clave) return {};
  for (const auto& e : kEmblemas) {
    if (e.clave != clave) continue;
    Retrato r;
    r.iniciales = e.iniciales;
    r.color = e.color;
    if (!sesion.drawer) return r;
    ingame::style::Pic pic;
    if (e.icono) {
      pic = ingame::style::Img(e.icono);
    } else {
      if (v.forma < -1 || e.clave == "bab" || !v.traje.empty()) return r;
      // TeamFighterFace prueba caras/<plaza> antes del proveedor real.
      // Compartir el lector del HUD, incluido el caso de invitado fuera de página.
      r.tex = render::CaraHud(clave, std::max(0, v.forma));
      if (!valida(r.tex)) { r.tex = {}; return r; }
      r.w = r.h = 120;
      r.uv0 = {36.f / 256, 0};
      r.uv1 = {156.f / 256, 120.f / 128};
      return r;
    }
    if (valida(pic.tex) && pic.w > 0 && pic.h > 0) {
      r.tex = pic.tex;
      r.w = pic.w;
      r.h = pic.h;
    }
    return r;
  }
  return {};
}
Retrato Cara(const char* clave, const Variante& v) {
  // El marcador no distingue trajes: mejor la cara de serie que unas iniciales.
  const auto r = Obtener(clave, v);
  return r ? r : Obtener(clave, {std::max(0, v.forma), {}});
}
Variante ParaAR(const std::string& clave, int forma) {
  if (forma < 0 || clave == "bab") return {forma, {}};
  const auto pj = b3::ResolverLuchador(clave.c_str(), forma);
  if (pj.traje <= 0) return {forma, {}};
  if (clave == "trf" && !pj.es_mod && pj.id_b3 == 8 &&
      (pj.traje == 2 || (pj.traje >= 3 && pj.traje == trunks20::Traje())))
    return {forma, "armadura"};
  return {forma, "t" + std::to_string(pj.traje)};
}

// Solo cuentan las formas que SimMapa::Iniciar puede desplegar. La radio
// no hereda ni la última selección del editor ni un premio recién obtenido.
static int FormaUnica(const CatalogoAR& cat, const std::string& clave) {
  int unica = -1;
  if (const auto* p = cat.BuscarPersonaje(clave)) {
    for (const auto& f : p->formas) {
      if (!f.con_hp_base || f.hp_base <= 0) continue;
      if (unica >= 0) return -1;
      unica = f.forma;
    }
  }
  return unica;
}

// En la presentación de Namek hablan los diez cuerpos de la misión siguiente.
// En M14 se identifica el que está más cerca de Nara entre los cuatro iniciales.
static int CoolerDeNara(const CatalogoAR& cat, const DefMision& m) {
  const auto* b = cat.BuscarBioma(m.bioma);
  const auto nara = std::find_if(m.ciudades.begin(), m.ciudades.end(),
                                 [](const auto& c) { return c.id_ciudad == 21; });
  if (!b || nara == m.ciudades.end()) return -2;
  const DefUnidadMision* voz = nullptr;
  float minimo = 0;
  bool empate = false;
  int cuerpos = 0;
  for (const auto& e : m.enemigos) {
    if (e.grupo != "inicial" || e.clave != "coo") continue;
    ++cuerpos;
    const float x = (e.x - nara->x) * (b->max_x - b->min_x);
    const float z = (e.z - nara->z) * (b->max_z - b->min_z);
    const float d = x * x + z * z;
    if (!voz || d < minimo) {
      voz = &e;
      minimo = d;
      empate = false;
    } else if (d == minimo) empate = true;
  }
  return cuerpos == 4 && !empate && voz && voz->plaza == 4 ? voz->forma : -2;
}

Variante ParaDialogo(const Interfaz& u, const std::string& clave) {
  if (!u.escena || clave.empty()) return {};
  if (u.escena == &u.escena_cierre) {
    const bool rival = clave == u.rival_duelo && (clave != u.jugador_duelo || u.saldo_duelo > 0);
    return rival ? u.vista_rival : u.vista_jugador;
  }
  if (u.destino == Pantalla::Duelo) {
    const auto s = u.sim.SolicitudActual();
    if (s.pendiente) {
      const bool j = s.jugador_clave == clave, r = s.rival_clave == clave;
      if (j && r && s.forma_j != s.forma_r) return {-2, {}};
      if (j || r) return ParaAR(clave, j ? s.forma_j : s.forma_r);
    }
  }
  // El controlador conserva el nodo hasta cerrar el epílogo. No recalcular
  // la plantilla con las nuevas formas desbloqueadas al repartir los premios.
  const auto* m = u.Mision();
  // El doble enemigo no habla por el aliado. Si el usuario lo ha sustituido
  // en el posjuego, el aliado puede seguir interviniendo por radio.
  if (!m && u.escena->id == "cap4_int9_b" && clave == "coo") {
    const auto* siguiente = u.cat.BuscarMision(13);
    if (!siguiente || siguiente->enemigos.size() != 10) return {-2, {}};
    const int f = siguiente->enemigos.front().forma;
    for (const auto& e : siguiente->enemigos)
      if (e.clave != clave || e.forma != f) return {-2, {}};
    return ParaAR(clave, f);
  }
  bool voz_aliada = u.escena->voz_aliada == clave;
  if (m && !m->duelo_directo && u.destino != Pantalla::Duelo &&
      (u.escena->id == u.Nodo().dialogo_inicio || u.escena->id == u.Nodo().dialogo_fin)) {
    // El reparto del guion conserva el bando aunque el jugador cambie de equipo.
    // Una plaza aliada determina la identidad, nunca la forma de un sustituto.
    for (const auto& a : m->aliados)
      if (a.plaza >= 0 && a.plaza < CupoEquipo(*m) && a.clave == clave) voz_aliada = true;
    if (!voz_aliada) {
      if (m->id == 14 && u.escena->id == "cap4_mis14_a" && clave == "coo")
        return ParaAR(clave, CoolerDeNara(u.cat, *m));
      // El posjuego permite tener al mismo luchador a ambos lados.
      int rival = -1;
      for (const auto& e : m->enemigos) {
        if (e.clave != clave) continue;
        if (rival >= 0 && rival != e.forma) return {-2, {}};
        rival = e.forma;
      }
      if (rival >= 0) return ParaAR(clave, rival);
    }
  }
  int forma = -1;
  if (m && (u.destino == Pantalla::Duelo || u.escena->id == u.Nodo().dialogo_fin) &&
      u.sim.MisionId() == m->id) {
    forma = u.sim.FormaDeUnidad(clave, voz_aliada);
  } else if (m && u.escena->id == u.Nodo().dialogo_inicio) {
    const auto equipo = ResolverEquipo(u.cat, u.partida, *m, u.partida.Equipo());
    auto sumar = [&](int f) {
      forma = f < 0 || (forma != -1 && forma != f) ? -2 : f;
    };
    int plazas = 0;
    for (const auto& a : m->aliados) {
      if (++plazas > CupoEquipo(*m)) break;
      if (a.plaza >= 0 && a.plaza < CupoEquipo(*m)) {
        if (equipo[a.plaza] == clave)
          sumar(FormaPermitida(u.cat, u.partida, *m, a.plaza, clave, u.partida.FormaElegida(clave)));
      } else if (a.clave == clave) sumar(a.forma);
    }
    for (const auto& e : m->enemigos) {
      if (!voz_aliada && e.clave == clave) sumar(e.forma);
      if (m->duelo_directo) break;
    }
  }
  if (forma == -1) forma = FormaUnica(u.cat, clave);
  // El locutor por radio viste la armadura propia aunque no ocupe plaza.
  // Una forma contradictoria no autoriza esta excepción.
  if (forma == -1 && clave == "trf") return {-1, "armadura"};
  return ParaAR(clave, forma);
}

bool Versus(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
  if (!sesion.drawer) return false;
  const float h = (std::min)(p1.y - p0.y, (p1.x - p0.x) * (100.f / 237));
  const float y = .5f * (p1.y + p0.y - h);
  if (chrome::Dibujar(dl, chrome::Pieza::Versus, {p0.x, y}, {p1.x, y + h})) return true;
  // El extractor de interfaz de B3 registra el emblema del torneo desde el AFS.
  // El cierre WINNER lo posee el combate nativo hasta NotificarFinCombate.
  auto pic = ingame::style::Img("vs_torneo");
  return ajustar(dl, pic.tex, pic.w, pic.h, p0, p1, false, IM_COL32_WHITE);
}
}  // namespace dbz3::another_road::retratos
