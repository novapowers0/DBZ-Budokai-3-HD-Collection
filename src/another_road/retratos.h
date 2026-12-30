// SPDX-License-Identifier: MIT
#pragma once

#include <imgui.h>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>
#include "pack_sb2.h"

namespace dbz3::another_road {
struct Interfaz;
enum class Sprite {
#define AR_SPRITE(k) k,
#include "sprites_ar.inc"
#undef AR_SPRITE
  Total
};
// Solo la sesión de dibujo posee texturas. Ninguna vista retiene el ID entre fotogramas.
void IniciarFotogramaAR();
bool GraficosDisponiblesAR();
unsigned GeneracionAR();
ImTextureID TexturaAR(const std::string& nombre);
// Textura RGBA calculada en CPU la primera vez y en cada recreación del renderer.
ImTextureID TexturaGeneradaAR(const std::string& nombre, int w, int h,
                              const std::function<std::vector<uint8_t>()>& crear);
bool DrawAtlasSprite(ImDrawList* dl, Sprite clave, ImVec2 p0, ImVec2 p1, ImU32 tint = IM_COL32_WHITE);
bool DibujarImagenAR(ImDrawList* dl, const std::string& nombre, ImVec2 p0, ImVec2 p1, bool cubrir = false,
                     ImU32 tint = IM_COL32_WHITE);
bool NueveCortesAR(ImDrawList* dl, const std::string& nombre, ImVec2 p0, ImVec2 p1, float margen);
}  // namespace dbz3::another_road

namespace dbz3::another_road::chrome {
enum class Pieza;
bool Dibujar(ImDrawList* dl, Pieza pieza, ImVec2 p0, ImVec2 p1, ImU32 tint = IM_COL32_WHITE);
}  // namespace dbz3::another_road::chrome

namespace dbz3::another_road::retratos {

struct Retrato {
  ImTextureID tex{};
  float w = 0, h = 0;
  ImVec2 uv0{0, 0}, uv1{1, 1};
  ImU32 color = IM_COL32(105, 121, 145, 255);
  const char* iniciales = "?";
  explicit operator bool() const { return tex != ImTextureID{}; }
};
// Recorte sin deformar para un hueco de esa proporción (ancho / alto): centrado y desde la cabeza.
inline Retrato Recortar(Retrato r, float proporcion, float parte = 1) {
  if (r.w <= 0 || r.h <= 0 || proporcion <= 0) return r;
  const float w = std::min(r.w, r.h * proporcion) * parte, h = w / proporcion;
  const float du = (r.uv1.x - r.uv0.x) / r.w, dv = (r.uv1.y - r.uv0.y) / r.h;
  r.uv0.x += (r.w - w) * .5f * du;
  r.uv1 = {r.uv0.x + w * du, r.uv0.y + h * dv};
  r.w = w;
  r.h = h;
  return r;
}

// Índices de Another Road, anteriores al remapeo de ResolverLuchador.
// -1 significa que el guion no determina la forma. El traje vacío es el de serie.
struct Variante {
  int forma = -1;
  std::string traje;
};
enum class EstadoBusto { Falta, Exacto, Neutro, SinForma, Pose };
struct ResultadoBusto {
  EstadoBusto estado = EstadoBusto::Falta;
  std::string recurso;
  bool miraDerecha = false;
  const MarcoLamina* marco = nullptr;
};
inline bool IdentidadBusto(std::string_view clave) {
  constexpr std::string_view ids[] = {
    "gok","ghl","ghm","vgt","trx","kll","pic","frz","18g","cel","bul","coo","brl","gtx","ggt","vto",
    "pkh","jnb","ghf","bum","bus","dbr","bdk","trf","bab","b3_1","b3_2","b3_5","b3_6","b3_12",
    "b3_13","b3_14","b3_15","b3_16","b3_17","b3_18","b3_19","b3_20","b3_21","b3_28","b3_29",
    "b3_32","b3_41","b3_42","b3_43","b3_76"
  };
  for (auto k : ids) if (k == clave) return true;
  return false;
}
// Lado derecho de la pantalla => mirada a la izquierda.
constexpr bool Voltear(bool ladoDerecho, bool miraDerecha) { return ladoDerecho == miraDerecha; }

template<class Cargar>
ResultadoBusto ResolverBusto(const std::string& clave, const Variante& v, std::string_view gesto, Cargar cargar,
                             bool ladoDerecho = true) {
  ResultadoBusto r;
  if (clave == "trx") return ResolverBusto("trf", v, gesto, cargar, ladoDerecho);  // el mismo Trunks, con chaqueta y espada
  if (!IdentidadBusto(clave) || v.forma < -1 || v.forma > 7) return r;
  const auto& traje = v.traje;
  const bool armadura = traje == "armadura" && clave == "trf";
  if (!traje.empty() && !armadura &&
      (traje.size() < 2 || traje.size() > 10 || traje[0] != 't' ||
       traje.find_first_not_of("0123456789", 1) != traje.npos)) return r;
  const bool dialogo = !gesto.empty();
  if (gesto.empty()) gesto = "normal";
  const bool valido = gesto == "normal" || gesto == "sonrisa" || gesto == "grito" ||
                      gesto == "sorpresa" || gesto == "herido" || gesto == "enfadado";
  // La lámina conserva la pose del personaje. No certifica seis expresiones.
  if (valido) {
    // Cara del gesto en la copia local del jugador. Si falta, sigue la pose de siempre.
    if (dialogo)
      if (const auto* d = GestoLocal(clave, v.forma, traje, gesto); d && cargar(d->nombre, d->miraDerecha)) {
        const bool sustituta = gesto != "normal" && d == GestoLocal(clave, v.forma, traje, "normal");
        return {sustituta ? EstadoBusto::Neutro : EstadoBusto::Exacto, d->nombre, d->miraDerecha, &d->marco};
      }
    if (dialogo && clave == "pkh" && traje.empty() && v.forma <= 0 &&
        cargar(kPaikuhanDialogo.nombre, kPaikuhanDialogo.miraDerecha))
      return {EstadoBusto::Pose, kPaikuhanDialogo.nombre, kPaikuhanDialogo.miraDerecha, &kPaikuhanDialogo.marco};
    // Con el pack local se mantiene la misma dirección de arte en las réplicas.
    // Una pose sigue siendo una pose, aunque la frase pida un gesto concreto.
    if (const auto* d = BustoLocal(clave, v.forma, traje, ladoDerecho);
        d && cargar(d->nombre, d->miraDerecha))
      return {EstadoBusto::Pose, d->nombre, d->miraDerecha, &d->marco};
    if (const auto* m = BuscarLamina(clave, v.forma, traje); m && cargar(kLaminaSB2, m->MiraDerecha()))
      return {EstadoBusto::Pose, kLaminaSB2, m->MiraDerecha(), m};
  }
  auto probar = [&](const std::string& nombre, EstadoBusto estado, bool mira) {
    if (!cargar(nombre, mira)) return false;
    r = {estado, nombre, mira};
    return true;
  };
  // Sólo entra aquí material revisado. La orientación pertenece al archivo.
  const auto serie = "bustos/sb2/" + clave + "/" + (traje.empty() ? "base" : traje) +
                     (v.forma < 0 ? "/guion_" : "/f" + std::to_string(v.forma) + "_");
  const auto exacto = v.forma < 0 ? EstadoBusto::SinForma : EstadoBusto::Exacto;
  auto buscar = [&](std::string_view g, EstadoBusto estado) {
    const auto prefijo = serie + std::string(g);
    // Si existen las dos miradas, usar la que apunta al centro sin invertir el traje.
    if (probar(prefijo + (ladoDerecho ? "_i" : "_d"), estado, !ladoDerecho) ||
        probar(prefijo + (ladoDerecho ? "_d" : "_i"), estado, ladoDerecho)) return true;
    // Armadura de guion o forma base con el traje confirmado. Nunca la transformación.
    if (armadura && (v.forma == 0 || v.forma == -1))
      return probar(g == "normal" ? "bustos/trf_armadura" : "bustos/trf_armadura_" + std::string(g), estado, true);
    if (!traje.empty()) return false;
    if (clave == "bab" && (v.forma == -1 || v.forma == 0) && (g == "grito" || g == "sonrisa"))
      return probar("bustos/bab_" + std::string(g), estado, false);
    if (clave == "gok" && v.forma == 2 && g == "sonrisa")
      return probar("bustos/gok_dorado", estado, false);
    if (clave == "brl" && v.forma == 0 && g == "enfadado")
      return probar("bustos/brl_controlado", estado, false);
    return false;
  };
  if (valido && buscar(gesto, exacto)) return r;
  if (gesto != "normal" && buscar("normal", EstadoBusto::Neutro)) return r;
  // Última pose disponible de la misma forma. Conserva el dibujo al ceder
  // la voz, sin contabilizar como exacta una expresión que no existe.
  if (traje.empty()) {
    if (clave == "bab" && (v.forma == -1 || v.forma == 0) && gesto != "sonrisa")
      probar("bustos/bab_sonrisa", EstadoBusto::Pose, false);
    if (clave == "gok" && v.forma == 2 && gesto != "sonrisa")
      probar("bustos/gok_dorado", EstadoBusto::Pose, false);
    if (clave == "brl" && v.forma == 0 && gesto != "enfadado")
      probar("bustos/brl_controlado", EstadoBusto::Pose, false);
  }
  return r;
}

Variante ParaAR(const std::string& clave, int forma);
Variante ParaDialogo(const Interfaz& u, const std::string& clave);
// Para iconos sin contexto solo se pide la identidad. Una reserva nunca vuelve
// al PNG general de otra serie ni al anfitrión de un proveedor.
Retrato Obtener(const char* clave, const Variante& v = {});
// Cara para los círculos: la del marcador del combate, y si falta, la del traje de serie.
Retrato Cara(const char* clave, const Variante& v);
bool Versus(ImDrawList* dl, ImVec2 p0, ImVec2 p1);

}  // namespace dbz3::another_road::retratos
