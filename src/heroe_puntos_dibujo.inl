// dbz3 - Modo Heroe: placa del punto del mapa. Se incluye en modos.cpp tras heroe_v2_cruce.inl. Solo sale junto a un punto, en un
// reto con reloj o unos segundos tras un premio, siempre abajo: el centro (el personaje) y el resto del mapa quedan libres.
#include "heroe_puntos.h"
namespace dbz3::campaigns { long long AhoraMs(); bool LeerPlacaPunto(dbz3::heroe::puntos::Placa& p); }
namespace dbz3::heroe_ui::v2 {
#include "heroe_puntos_mapa.inl"
inline void FlechaRumbo(ImDrawList* dl, const S::Area& q, float cx, float cy, float giro, float k) {
  const float s = std::sin(giro), c = std::cos(giro);
  const auto pt = [&](float a, float b) { return q.At(cx + k * (a * c - b * s), cy - k * (a * s + b * c)); };   // a = derecha, b = arriba
  dl->AddTriangleFilled(pt(0, 24), pt(16, -16), pt(-16, -16), IM_COL32(0, 0, 0, 200));
  dl->AddTriangleFilled(pt(0, 18), pt(11, -12), pt(-11, -12), IM_COL32(255, 206, 46, 255));
}
// Volando sin nada mas en pantalla: que hay cerca y hacia donde, y los botones. Letra pequena, sin panel.
inline void GuiaVuelo(ImDrawList* dl, const S::Area& q, const dbz3::heroe::puntos::Placa& p) {
  auto filas = p.cerca;
  if (!p.historia.empty()) filas.insert(filas.begin(), {p.historia, p.historia_giro});   // la historia, siempre la primera
  float y = 836 - 32 * float(filas.size());
  for (const auto& [nombre, giro] : filas) {
    FlechaRumbo(dl, q, 56, y, giro, 0.55f);
    Texto(dl, q, 78, y, 21, nombre, 0, 0, false, false, 330);
    y += 32;
  }
  float x = 40;
  for (const auto& [boton, txt] : {std::pair<const char*, const char*>{"A", p.luchar.c_str()},   // solo cuando A lanzaria el combate de verdad
                                   {"BACK", dbz3::i18n::T("Habitación", "Room")},
                                   {"START", dbz3::i18n::T("Menú y salir", "Menu and exit")}}) {
    if (!*txt || (boton[0] == 'B' && !HabitacionActiva())) continue;
    x += S::Glyph(dl, boton, q.At(x, 868), 28 * q.s) / q.s + 8;
    Texto(dl, q, x, 868, 20, txt, 0, 0);
    x += Ancho(20 * q.s, txt) / q.s + 24;
  }
}
inline void DibujarPuntos(ImDrawList* dl) {
  dbz3::heroe::puntos::Placa p;
  if (!dbz3::campaigns::LeerPlacaPunto(p)) return;
  S::Area q = LienzoImagen(), guia = q;
  if (p.mapa.abierto && dbz3::campaigns::AhoraMs()-p.ms < 120) {
    mapa_poi::Dibujar(dl,q,p.mapa);
    // Mover solamente la placa de proximidad, fuera de la esquina del mapa y por encima de la barra de las Bolas.
    q.p0.x -= 286.f*q.s;
    q.p1.x -= 286.f*q.s;
    q.p0.y -= 135.f*q.s;
    q.p1.y -= 135.f*q.s;
    guia = q;   // la guia vuelve al borde izquierdo (se salia de la pantalla) y sube para no pisar la placa
    guia.p0.x += 286.f*q.s;
    guia.p0.y -= 75.f*q.s;
  }
  if (!p.titulo.empty()) {
    constexpr float x0 = 400, x1 = 1200, y0 = 738, y1 = 862;
    if (const S::Pic pl = S::Img(kPiezaPlacaDu)) S::DrawPic(dl, pl, q.At(x0, y0), q.At(x1, y1), ImVec4(1, 7, 442, 67));
    else Caja(dl, q, x0, y0, x1, y1, 215);
    const float tx = p.cara >= 0 ? x0 + 140 : x0 + 44;
    if (p.cara >= 0) cruce::Cara(dl, q, p.cara, "", x0 + 78, (y0 + y1) * 0.5f, 46);
    Texto(dl, q, tx, y0 + 32, 29, p.titulo, 0, 2, false, false, x1 - 130 - tx);
    Texto(dl, q, x1 - 36, y0 + 32, 21, p.cuenta, 2, 0);
    Texto(dl, q, tx, y0 + 64, 22, p.texto, 0, 0, false, false, x1 - 36 - tx);
    float x = tx;
    for (const auto& [boton, txt] : {std::pair<const char*, const std::string&>{"A", p.x}, {"Y", p.y}}) {
      if (txt.empty()) continue;
      const float tecla = std::max(38.0f, S::Glyph(dl, boton, q.At(x, y0 + 96), 30 * q.s) / q.s + 8);
      Texto(dl, q, x + tecla, y0 + 96, 22, txt, 0, 0, false, false, 210);
      x += tecla + std::min(210.0f, Ancho(22 * q.s, txt) / q.s) + 26;
    }
    Texto(dl, q, x1 - 36, y0 + 96, 21, p.premio, 2, 2, false, false, x1 - 36 - x);
    // No hay ventana que cerrar: la placa se va al alejarse. El pie lo dice (tienda, carrera, busqueda...).
    if (!p.mapa.abierto && p.cara < 0) {   // sin icono: se sale moviendose, y "LS" seria pulsar la palanca
      const char* salir = dbz3::i18n::T("Aléjate volando para salir", "Fly away to leave");
      const float w = Ancho(25 * q.s, salir) / q.s + 48;
      Caja(dl, q, 1585 - w, kAyudaY - 28, 1585, kAyudaY + 28);
      Texto(dl, q, 1585 - w * 0.5f, kAyudaY, 25, salir, 1, 2);
    }
    return;
  }
  if (!p.solo_aviso) GuiaVuelo(dl, guia, p);
  const std::string& linea = p.aviso.empty() ? p.reloj : p.aviso;
  if (linea.empty() && p.barra < 0) return;
  const float medio = std::clamp(Ancho(25 * q.s, linea) / q.s * 0.5f + 30, 130.0f, 480.0f);
  Caja(dl, q, 800 - medio, 806, 800 + medio, p.barra >= 0 ? 868.0f : 850.0f, 185);
  Texto(dl, q, 800, 829, 25, linea, 1, p.aviso.empty() ? 0 : 2, false, false, 2 * medio - 40);
  if (p.giro < 50) FlechaRumbo(dl, q, 800 - medio - 34, 837, p.giro, 1);   // hacia la siguiente marca
  if (p.barra >= 0) BarraFina(dl, q, 800 - medio + 24, 855, 800 + medio - 24, p.barra, 9);
}
}  // namespace dbz3::heroe_ui::v2
