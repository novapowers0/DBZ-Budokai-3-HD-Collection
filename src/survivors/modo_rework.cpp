// Dragon Budokai Survivors, rework 1.5.8 (dbz3_survivors_rework): lo que se ve de las reglas nuevas en la partida. La logica esta en rework.inl.
// Suelo del Torneo de Cell con las losas y la hierba del propio juego, objetivo del guion con su Bola de Dragon, estela y sonido del
// teletransporte de B3, y el marcador (firma, esquive, Bolas, objetivo, botones la primera partida).
#include "src/survivors/modo_interno.h"   // desde la raiz: el compilador por capas (compila.py) la encuentra igual

namespace dbz3::survivors::interno {

namespace {
constexpr float kLosa = 2.0f, kCanto = 0.9f;   // lado de una losa y alto del canto del ring, en unidades de mundo

// Rejilla con la textura repetida en el plano del suelo (v = 0 arriba = +y). alfa(ix, iy) por vertice.
template <class V, class F>   // V = Modo::Vista
void Rejilla(ImDrawList* dl, const V& v, const ps2::Tex* t, int x0, int y0, int nx, int ny, float celda, float tesela, F alfa) {
  if (!t || nx <= 0 || ny <= 0) return;
  dl->PushTextureID(t->id());
  dl->PrimReserve(nx * ny * 6, (nx + 1) * (ny + 1));
  const unsigned base = dl->_VtxCurrentIdx;
  for (int j = 0; j < ny; ++j)
    for (int i = 0; i < nx; ++i) {
      const unsigned a = base + unsigned(j * (nx + 1) + i), c = a + unsigned(nx + 1);
      for (const unsigned k : {a, a + 1, c + 1, a, c + 1, c}) dl->PrimWriteIdx(ImDrawIdx(k));
    }
  for (int j = 0; j <= ny; ++j)
    for (int i = 0; i <= nx; ++i) {
      const float x = float(x0 + i) * celda, y = float(y0 + j) * celda;
      dl->PrimWriteVtx(v.P(x, y), ImVec2(x / tesela, -y / tesela), IM_COL32(255, 255, 255, int(255 * std::clamp(alfa(x0 + i, y0 + j), 0.0f, 1.0f))));
    }
  dl->PopTextureID();
}

const char* Que(Momento m) {
  switch (m) {
    case Momento::Caza: return T::T("Derrota al que lleva la Bola de Dragón", "Beat the one carrying the Dragon Ball");
    case Momento::Esfera: return T::T("Recoge la Bola de Dragón", "Grab the Dragon Ball");
    default: return T::T("Aguanta dentro del círculo", "Hold your ground inside the circle");
  }
}
}  // namespace

void Modo::SueloRework(ImDrawList* dl, const Vista& v, float W, float H) {
  const EstadoRework& rw = j_->rw;
  // lo que se ve, en celdas de 4 unidades
  constexpr float kC = 4.0f;
  const auto suelo = [](float x) { return int(std::floor(x)); };
  const float vx0 = v.jx - v.cx / v.S, vx1 = v.jx + (W - v.cx) / v.S, vy0 = v.jy - (H - v.cy) / (v.S * v.sp), vy1 = v.jy + v.cy / (v.S * v.sp);
  const int x0 = suelo(vx0 / kC), y0 = suelo(vy0 / kC), nx = suelo(vx1 / kC) - x0 + 1, ny = suelo(vy1 / kC) - y0 + 1;
  Rejilla(dl, v, Arte("nativo/hierba.png"), x0, y0, nx, ny, kC, 4.0f, [](int, int) { return 1.0f; });
  // calvas de tierra, y tierra pisada alrededor del ring
  Rejilla(dl, v, Arte("nativo/tierra.png"), x0, y0, nx, ny, kC, 4.0f, [&](int i, int j) {
    const float d = std::max(std::fabs(i * kC - rw.cx), std::fabs(j * kC - rw.cy)) - j_->Mapa().a;
    const float r = float(Mezcla(i, j, 71) % 100u) * 0.01f;
    return std::max(r > 0.72f ? (r - 0.6f) * 2.4f : 0.0f, d < 3.0f ? 1.0f : d < 7.0f ? 0.55f * (7.0f - d) / 4.0f : 0.0f);
  });
  // piedras y crateres del juego, siempre bajos: no tapan a nadie
  static constexpr struct { const char* t; float ancho; } kP[] = {{"nativo/rocas.png", 0.9f}, {"nativo/cascotes.png", 1.5f}, {"nativo/crater.png", 2.4f}, {"nativo/cratera.png", 3.2f}};
  constexpr float kP0 = 5.0f;
  for (int j = suelo(vy1 / kP0) + 1; j >= suelo(vy0 / kP0) - 1; --j)
    for (int i = suelo(vx0 / kP0) - 1; i <= suelo(vx1 / kP0) + 1; ++i) {
      const uint32_t h = Mezcla(i, j, 72);
      if (h % 100u > 45u) continue;
      const float x = (float(i) + 0.2f + float((h >> 8) % 60u) * 0.01f) * kP0, y = (float(j) + 0.2f + float((h >> 16) % 60u) * 0.01f) * kP0;
      if (std::max(std::fabs(x - rw.cx), std::fabs(y - rw.cy)) < j_->Mapa().a + 1.6f) continue;
      const auto& p = kP[(h >> 24) % 4u];
      const ps2::Tex* t = Arte(p.t);
      if (!t || t->w <= 0) continue;
      const bool plano = (h >> 24) % 4u >= 2;
      const float s = p.ancho * v.S * 0.5f, al = plano ? s : s * t->h / t->w;
      const ImVec2 c = v.P(x, y);
      if (plano) DibujarGirada(dl, t, c, ImVec2(s, s), 0, v.sp, IM_COL32(255, 255, 255, 210));
      else DibujarImagen(dl, t, ImVec2(c.x - s, c.y - al * 1.6f), ImVec2(c.x + s, c.y + al * 0.4f), IM_COL32_WHITE);
    }
  if (rw.ring <= 0) return;

  // ---- el ring: losas del Torneo; las que quedan fuera al cerrarse se agrietan y se hunden
  const ps2::Tex *losa = Arte("nativo/losa.png"), *rota = Arte("nativo/losarota.png"), *canto = Arte("nativo/canto.png"), *casc = Arte("nativo/cascotes.png");
  if (!losa || !rota) return;
  const int n = int(std::ceil(j_->Mapa().a / kLosa));   // losas por medio lado
  const bool cierra = rw.ring > rw.ring_meta + 0.02f;
  const float pul = 0.5f + 0.5f * std::sin(t_ * 9.0f);
  for (int j = n - 1; j >= -n; --j) {
    const float ly = rw.cy + float(j) * kLosa;
    if (ly > vy1 + 1 || ly + kLosa < vy0 - 2) continue;
    for (int i = -n; i < n; ++i) {
      const float lx = rw.cx + float(i) * kLosa;
      if (lx > vx1 || lx + kLosa < vx0) continue;
      const float borde = kLosa * float(std::max(std::max(i + 1, -i), std::max(j + 1, -j)));   // lo que mide el medio ring para que quepa entera
      const float hund = std::clamp((borde - rw.ring) / 1.2f, 0.0f, 1.0f);                       // 0 en su sitio, 1 caida
      const uint32_t h = Mezcla(i, j, 73);
      if (hund >= 1) {   // queda el hueco con cascotes
        if (casc && h % 3u == 0) {
          const ImVec2 c = v.P(lx + 1.0f, ly + 0.8f);
          const float s = v.S * (0.5f + float((h >> 8) % 40u) * 0.01f);
          DibujarImagen(dl, casc, ImVec2(c.x - s, c.y - s * 0.6f), ImVec2(c.x + s, c.y + s * 0.4f), IM_COL32(200, 195, 190, 255));
        }
        continue;
      }
      const float baja = hund * hund * kCanto * v.S, tiembla = hund > 0 ? 0.05f * v.S * std::sin(t_ * 60.0f + float(h & 7u)) : 0;
      ImVec2 a = v.P(lx, ly + kLosa), b = v.P(lx + kLosa, ly);
      a.x += tiembla, b.x += tiembla, a.y += baja, b.y += baja;
      const bool peligro = cierra && borde > rw.ring_meta + 0.02f;
      const int g = int(255 * (1 - 0.45f * hund));
      const ImU32 col = peligro ? IM_COL32(g, int(g * (0.62f + 0.3f * pul)), int(g * (0.55f + 0.3f * pul)), 255) : IM_COL32(g, g, g, 255);
      dl->AddImage((hund > 0 || peligro || h % 13u == 0 ? rota : losa)->id(), a, b, ImVec2(0, 0), ImVec2(1, 1), col);
    }
  }
  // canto de delante, a la medida del ring de ahora
  if (canto) {
    const float m = std::min(rw.ring, float(n) * kLosa);
    const ImVec2 a = v.P(rw.cx - m, rw.cy - m), b = v.P(rw.cx + m, rw.cy - m);
    const float alto = kCanto * v.S * std::max(0.3f, v.cp);
    dl->AddImage(canto->id(), a, ImVec2(b.x, b.y + alto), ImVec2(0, 0), ImVec2(m * 2 / kLosa, 1), IM_COL32(205, 205, 205, 255));
    dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + alto), ImVec2(b.x, b.y + alto * 1.5f), IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
  }
}

void Modo::MundoRework(ImDrawList* dl, const Vista& v) {
  const Juego& j = *j_;
  const EstadoRework& rw = j.rw;
  const auto cerco = [&](float x, float y, float r, float pct, uint32_t rgb) {   // el anillo de ki del juego: contorno y lo que llevas
    if (!fx_.anillo || !fx_.halo) return;
    const ImVec2 c = v.P(x, y);
    const float d = 2 * r * v.S * (1.0f + 0.02f * std::sin(t_ * 5.0f));
    Spr(dl, fx_.anillo, c, d, d * v.sp, IM_COL32(0, 0, 0, 120));
    Aditiva(dl, true);
    Spr(dl, fx_.anillo, c, d, d * v.sp, Rgb(rgb, 0.95f));
    if (pct > 0) Spr(dl, fx_.halo, c, d * 1.3f * pct, d * 1.3f * pct * v.sp, Rgb(rgb, 0.55f)), Spr(dl, fx_.anillo, c, d * pct, d * pct * v.sp, Rgb(rgb, 0.7f));
    Aditiva(dl, false);
  };
  if (rw.altar >= 0) cerco(rw.ax[rw.altar], rw.ay[rw.altar], j.Mapa().b, rw.carga, 0x60E0FF);
  if (rw.obj) {
    const bool zona = rw.obj_tipo == Momento::Zona, caza = rw.obj_tipo == Momento::Caza;
    cerco(rw.obj_x, rw.obj_y, zona ? 3.0f : 1.2f, zona ? rw.obj_prog / std::max(0.1f, rw.obj_meta) : 0, 0xFFC030);
    char ruta[40];
    std::snprintf(ruta, sizeof ruta, "nativo/esfera_%d.png", std::clamp(rw.esferas + 1, 1, kEsferas));
    if (const ps2::Tex* t = Arte(ruta)) {
      const ImVec2 p = v.P(rw.obj_x, rw.obj_y);
      const float s = v.S * (caza ? 0.38f : 0.5f), y = p.y - v.S * (caza ? 3.0f : zona ? 1.5f : 0.7f) - v.S * 0.12f * std::sin(t_ * 3.0f);
      if (fx_.halo) Aditiva(dl, true), Spr(dl, fx_.halo, ImVec2(p.x, y), s * 4, s * 4, Rgb(0xFFA020, 0.55f)), Aditiva(dl, false);
      DibujarImagen(dl, t, ImVec2(p.x - s, y - s), ImVec2(p.x + s, y + s), IM_COL32_WHITE);
    }
  }
  // esquive: la estela del teletransporte de B3, seis rayas a la altura de los huesos entre la salida y la llegada
  const float u = (j.datos->rework.esq_inv - rw.esq_t) / 0.28f;
  if (rw.esq_t > 0 && u < 1 && fx_.kame_raya) {
    static constexpr float kH[6] = {0.25f, 0.55f, 0.85f, 1.1f, 1.35f, 1.65f};
    const ImVec2 a = v.P(rw.esq_x, rw.esq_y), b = v.P(j.jugador.x, j.jugador.y);
    const float cola = std::clamp(u * 1.4f - 0.4f, 0.0f, 1.0f);   // la cola alcanza a la cabeza
    Aditiva(dl, true);
    for (int i = 0; i < 6; ++i) {
      const float h = kH[i] * v.S, dx = v.S * 0.12f * float((i % 3) - 1);
      Banda(dl, fx_.kame_raya, ImVec2(a.x + (b.x - a.x) * cola + dx, a.y + (b.y - a.y) * cola - h), ImVec2(b.x + dx, b.y - h), v.S * 0.10f, Rgb(0xA0D0FF, 0.9f * (1 - u)), true);
    }
    Aditiva(dl, false);
  }
}

void Modo::HudRework(ImDrawList* dl, float W, float H, float dt) {
  (void)dt;
  const Juego& j = *j_;
  const EstadoRework& rw = j.rw;
  if (j.estado != Estado::Jugando) return;
  const float m = 16 * k_, x = m + 6 * k_;
  char buf[160];
  // ---- columna izquierda, debajo de la vida: firma, esquive y Bolas
  const DefLuchador& l = j.Luchador();
  float y = 196 * k_;
  const float g = 40 * k_;
  const bool lista = j.FirmaLista();
  S::Glyph(dl, "X", ImVec2(x, y), g);
  const char* nombre = T::T(l.firma_es.c_str(), l.firma_en.c_str());
  const float gx = S::Glyph(nullptr, "X", ImVec2(0, 0), g), ga = S::Glyph(nullptr, "A", ImVec2(0, 0), g);
  const float bx = x + std::max(56 * k_, std::max(gx, ga) + 12 * k_), bw = 250 * k_, bh = 30 * k_;
  DibujarBarra(dl, "ki", ImVec2(bx, y - bh * 0.5f), ImVec2(bx + bw, y + bh * 0.5f), std::clamp(j.ki / std::max(0.01f, l.ki), 0.0f, 1.0f));
  if (lista && fx_.halo) {
    Aditiva(dl, true);
    Spr(dl, fx_.halo, ImVec2(bx + bw * 0.5f, y), bw * 1.25f, bh * 3.2f, Rgb(0xFFC040, 0.35f + 0.25f * std::sin(t_ * 8.0f)));
    Aditiva(dl, false);
  }
  TxtMax(dl, 25 * k_, ImVec2(bx + 12 * k_, y - 14 * k_), lista ? IM_COL32(255, 235, 120, 255) : IM_COL32(235, 240, 255, 230), nombre, bw - 24 * k_);
  y += 48 * k_;
  // Una tecla larga (Espacio) marca el mismo eje para la barra de firma y el texto de teletransporte.
  S::Glyph(dl, "A", ImVec2(x, y), g);
  TxtMax(dl, 26 * k_, ImVec2(bx, y - 15 * k_), j.EsquivesListos() > 0 ? IM_COL32_WHITE : IM_COL32(160, 165, 180, 255), T::T("Teletransporte", "Teleport"), 170 * k_);
  for (int i = 0; i < std::max(1, j.EsquivesListos()); ++i)
    Pieza3(dl, i < j.EsquivesListos() ? kPuntoMax : kPuntoVacio, ImVec2(16, 16), ImVec2(bx + (190 + 28 * float(i)) * k_, y), 26 * k_ / 24.0f);
  y += 48 * k_;
  const float e = 36 * k_, gap = 6 * k_, brilla = std::max(0.0f, 1.0f - (t_ - esf_msg_) / 1.2f);
  const ImVec2 ba(x - 8 * k_, y - e * 0.5f - 6 * k_), bb(x + float(kEsferas) * e + float(kEsferas - 1) * gap + 8 * k_, y + e * 0.5f + 6 * k_);
  dl->AddRectFilled(ba, bb, IM_COL32(6, 14, 28, 175), 10 * k_);
  dl->AddRect(ba, bb, IM_COL32(214, 128, 44, 165), 10 * k_, 0, 1.5f * k_);
  for (int i = 0; i < kEsferas; ++i) {
    std::snprintf(buf, sizeof buf, "nativo/esfera_%d.png", i + 1);
    const bool si = i < rw.esferas;
    const bool sig = rw.obj && i == rw.esferas;
    const float s = e * 0.5f * (si && i == rw.esferas - 1 ? 1.0f + 0.7f * brilla : 1.0f);
    const ImVec2 c(x + e * 0.5f + float(i) * (e + gap), y);
    if (!si) {
      dl->AddCircleFilled(c, e * 0.42f, IM_COL32(18, 22, 34, 210), 20);
      dl->AddCircle(c, e * 0.42f, sig ? IM_COL32(255, 210, 80, int(170 + 80 * std::sin(t_ * 6.0f))) : IM_COL32(130, 140, 165, 130), 20, sig ? 2.0f * k_ : 1.2f * k_);
    }
    if (const ps2::Tex* t = Arte(buf)) DibujarImagen(dl, t, ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), si ? IM_COL32_WHITE : IM_COL32(70, 76, 98, 150));
  }

  // ---- objetivo en curso: debajo del reloj (o de la barra del jefe), con su tiempo
  const float oy = BajoReloj() + (aviso_jefe_ < 0 || pres_t_ >= 0 ? 0 : aviso_rojo_ ? 128 : 66) * k_;
  if (rw.obj) {
    const bool zona = rw.obj_tipo == Momento::Zona;
    if (zona) std::snprintf(buf, sizeof buf, "%s  %d%%  ·  %d s", Que(rw.obj_tipo), int(100 * std::min(1.0f, rw.obj_prog / std::max(0.1f, rw.obj_meta))), int(std::ceil(rw.obj_t)));
    else std::snprintf(buf, sizeof buf, "%s  ·  %d s", Que(rw.obj_tipo), int(std::ceil(rw.obj_t)));
    const float fs = 32 * k_, tw = std::min(Medir(fs, buf).x, W - 900 * k_);
    const bool urge = rw.obj_t < 8 && std::fmod(t_, 0.5f) < 0.25f;
    if (pres_t_ >= 0) buf[0] = 0;   // con la presentacion del jefe solo queda la flecha: el rotulo caia sobre la cabeza del luchador
    else {
      const float pw = tw * 0.5f + 30 * k_, ph = 26 * k_;
      dl->AddRectFilled(ImVec2(W * 0.5f - pw, oy - ph), ImVec2(W * 0.5f + pw, oy + ph), IM_COL32(6, 14, 28, 210), ph);
      dl->AddRect(ImVec2(W * 0.5f - pw, oy - ph), ImVec2(W * 0.5f + pw, oy + ph), urge ? IM_COL32(255, 110, 80, 235) : IM_COL32(214, 128, 44, 215), ph, 0, 2.0f * k_);
    }
    TxtMax(dl, fs, ImVec2(W * 0.5f - tw * 0.5f, oy - fs * 0.52f), urge ? IM_COL32(255, 120, 90, 255) : IM_COL32_WHITE, buf, tw + 1);
    Flecha(dl, kFlechaEspecial, vista_.P(rw.obj_x, rw.obj_y), W, H, vista_.S * 1.0f, vista_.S * 1.6f);
  } else if (t_ - obj_msg_ < 2.2f) {
    const float a = std::min(1.0f, (2.2f - (t_ - obj_msg_)) * 2.0f);
    TxtC(dl, 36 * k_, ImVec2(W * 0.5f, oy), obj_ok_ ? Rgb(0xFFE060, a) : Rgb(0xFF8060, a), obj_txt_);
  }
  if (rw.fuera && std::fmod(t_, 0.6f) < 0.42f)   // el aviso va pegado a los pies, sin tapar al luchador
    TxtC(dl, 36 * k_, ImVec2(W * 0.5f, H * 0.55f + vista_.S * 0.95f), IM_COL32(255, 110, 70, 255), T::T("¡Fuera del ring!", "Out of the ring!"));

  // ---- los dos botones, la primera partida: hasta usar cada uno tres veces
  const bool ens_f = lista && usos_fir_ < 2, ens_e = !ens_f && usos_esq_ < 3 && j.tiempo > 3 && std::fmod(j.tiempo, 30.0f) < 13;   // a ratos: fijo tapaba esa franja a quien no esquiva
  if ((ens_f || ens_e)) {
    std::snprintf(buf, sizeof buf, "%s", ens_f ? T::T("¡Técnica firma lista!", "Signature move ready!") : T::T("Teletransporte: esquiva justo antes del golpe", "Teleport: dodge right before the hit"));
    const float fs = 32 * k_, gl = 44 * k_, gw = S::Glyph(nullptr, ens_f ? "X" : "A", ImVec2(0, 0), gl);
    const float max_tw = std::max(240 * k_, W - 180 * k_ - gw - 14 * k_);
    const float tw = std::min(Medir(fs, buf).x, max_tw), tot = gw + 14 * k_ + tw;
    const float px = W * 0.5f - tot * 0.5f, py = H - 175 * k_;
    const float pad_x = 28 * k_, pad_y = 28 * k_;
    dl->AddRectFilled(ImVec2(px - pad_x, py - pad_y), ImVec2(px + tot + pad_x, py + pad_y), IM_COL32(6, 14, 28, 215), pad_y);
    dl->AddRect(ImVec2(px - pad_x, py - pad_y), ImVec2(px + tot + pad_x, py + pad_y), IM_COL32(214, 128, 44, 225), pad_y, 0, 2.0f * k_);
    S::Glyph(dl, ens_f ? "X" : "A", ImVec2(px, py), gl);
    TxtMax(dl, fs, ImVec2(px + gw + 14 * k_, py - fs * 0.52f), IM_COL32_WHITE, buf, tw + 1);
  }
}

void Modo::EventoRework(const Evento& e) {
  const Juego& j = *j_;
  const DefMapa& mapa = j.Mapa();
  switch (e.tipo) {
    case TipoEvento::Esquive:
      ++usos_esq_;
      Lanzar(kPolvo, e.x, e.y, 0);
      SonarCombate("teletransporte", tactics::PrioSe::Tecnica, 0.5, -2, 83, t_voz_se_, 0);   // el del contraataque de B3: banco 1, efecto 83
      REXLOG_INFO("dbz3 survivors: rework: esquive {} t={:.1f}", j.rw.esquives, j.tiempo);
      break;
    case TipoEvento::EsquiveJusto:
      flash_ = std::max(flash_, 0.35f);
      obj_msg_ = t_, obj_ok_ = 1;
      std::snprintf(obj_txt_, sizeof obj_txt_, "%s", T::T("¡Esquive perfecto!", "Perfect dodge!"));
      REXLOG_INFO("dbz3 survivors: rework: esquive justo {} ki=+{:.2f} t={:.1f}", j.rw.justos, e.v, j.tiempo);
      break;
    case TipoEvento::Firma: {
      ++usos_fir_;
      const DefLuchador& l = j.Luchador();
      Aviso(T::T(l.firma_es.c_str(), l.firma_en.c_str()), false);
      Accion(kClipTecnica, std::max(0.6f, std::min(2.5f, e.v)), e.x, e.y);
      SonarCombate("firma", tactics::PrioSe::Muerte, 1.2, B3Jugador(), GritoAtaque(), t_voz_se_, 0);
      REXLOG_INFO("dbz3 survivors: rework: firma {} clase={} n={} t={:.1f}", l.firma_es, e.a, j.rw.firmas, j.tiempo);
      break;
    }
    case TipoEvento::AvisoMomento:
    case TipoEvento::MomentoYa:
      if (e.a >= 0 && size_t(e.a) < mapa.momentos.size()) {
        const auto& mo = mapa.momentos[size_t(e.a)];
        if (e.tipo == TipoEvento::AvisoMomento) Aviso(T::T(mo.es.c_str(), mo.en.c_str()), mo.tipo == Momento::Elite);
        REXLOG_INFO("dbz3 survivors: rework: momento {} tipo={} min={:.1f} {}", e.a, int(mo.tipo), mo.minuto, e.tipo == TipoEvento::AvisoMomento ? "aviso" : "ya");
      }
      break;
    case TipoEvento::Objetivo:
      obj_msg_ = t_, obj_ok_ = e.a;
      std::snprintf(obj_txt_, sizeof obj_txt_, "%s", e.a ? T::T("¡Bola de Dragón conseguida!", "Dragon Ball found!") : T::T("La Bola se ha escapado... volverá", "The Ball got away... it will return"));
      REXLOG_INFO("dbz3 survivors: rework: objetivo {} tipo={} t={:.1f}", e.a ? "conseguido" : "fallado", int(j.rw.obj_tipo), j.tiempo);
      break;
    case TipoEvento::EsferaTuya:
      esf_msg_ = t_;
      Lanzar(kRecoger, e.x, e.y, 0.9f, 2.0f);
      Sonar("esfera", 3, 0);
      REXLOG_INFO("dbz3 survivors: rework: esfera {} de {}", e.a, kEsferas);
      break;
    case TipoEvento::ReglaMapa: {
      const char* t = "";
      switch (mapa.regla) {
        case Regla::Ring: t = T::T("¡El ring se derrumba! Ve al centro", "The ring is collapsing! Get to the center"); break;
        case Regla::Viento: t = T::T("¡Tormenta de arena!", "Sandstorm!"); break;
        case Regla::Altares: t = e.v > 0 ? T::T("Se enciende un altar", "An altar lights up") : T::T("¡El altar te da su fuerza!", "The altar grants you power!"); break;
        case Regla::Hielo: t = T::T("¡Suelo helado!", "Icy ground!"); break;
        case Regla::Nave: t = T::T("¡Cambia la gravedad!", "Gravity shift!"); break;
        case Regla::Namek: t = e.v > 5 ? T::T("¡El planeta va a estallar!", "The planet is about to explode!") : ""; break;   // el suelo que revienta ya lleva su marca roja
        default: break;
      }
      if (*t) Aviso(t, true);
      if (mapa.regla == Regla::Ring) SonarCombate("ring", tactics::PrioSe::Muerte, 0.9, -1, kSeExplosion, t_explosion_se_, 0);
      REXLOG_INFO("dbz3 survivors: rework: regla {} v={:.1f} ring={:.1f}->{:.1f} t={:.1f}", int(mapa.regla), e.v, j.rw.ring, j.rw.ring_meta, j.tiempo);
      break;
    }
    case TipoEvento::PideEleccion:
      REXLOG_INFO("dbz3 survivors: rework: se abre {} t={:.1f}", e.a == 1 ? "pacto" : "deseo", j.tiempo);
      break;
    default: break;
  }
}

}  // namespace dbz3::survivors::interno
