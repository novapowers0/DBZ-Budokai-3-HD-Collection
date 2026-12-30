// dbz3 - Dragon Rogue rework: pantallas y flujo (continuacion de rogue_nuevo.inl; mismo namespace y candado).
namespace nuevo {

ImFont* FuenteN() {
  const auto& f = ::dbz3::launcher::ui::GetFonts();
  return f.menu ? f.menu : ImGui::GetFont();
}
float AnchoN(float size, const std::string& s) { return FuenteN()->CalcTextSizeA(size, FLT_MAX, 0, s.c_str()).x; }
void TxtC(ImDrawList* dl, ImVec2 c, float size, const std::string& s, bool gold, float maxw = 0) {
  S::MenuTextB3(dl, c, size, s.c_str(), gold, false, maxw);
}
void TxtL(ImDrawList* dl, ImVec2 p, float size, const std::string& s, bool gold, float maxw = 0) {
  float w = AnchoN(size, s.c_str());
  if (maxw > 0 && w > maxw) w = maxw;
  TxtC(dl, ImVec2(p.x + w * 0.5f, p.y), size, s, gold, maxw);
}
void TxtR(ImDrawList* dl, ImVec2 p, float size, const std::string& s, bool gold, float maxw = 0) {
  float w = AnchoN(size, s.c_str());
  if (maxw > 0 && w > maxw) w = maxw;
  TxtC(dl, ImVec2(p.x - w * 0.5f, p.y), size, s, gold, maxw);
}
std::vector<std::string> PartirN(const std::string& s, float size, float maxw) {
  std::vector<std::string> out;
  std::string line, word;
  auto pushWord = [&]() {
    if (word.empty()) return;
    // En japones no hay espacios: las frases (acaban en 。：、) se juntan sin hueco.
    const auto jp = [](const std::string& x) {
      return x.size() >= 3 && (x.ends_with("。") || x.ends_with("：") || x.ends_with("、") || x.ends_with("！"));
    };
    const std::string cand = line.empty() ? word : line + (jp(line) ? "" : " ") + word;
    if (AnchoN(size, cand) <= maxw) {
      line = cand;
      word.clear();
      return;
    }
    if (!line.empty()) {
      out.push_back(line);
      line.clear();
    }
    std::string cur;
    const bool cjk = std::any_of(word.begin(), word.end(), [](char x) { return (unsigned char)x >= 0xE3; });
    for (size_t i = 0; i < word.size();) {
      size_t len = 1;
      const unsigned char c = (unsigned char)word[i];
      if (c >= 0xF0) len = 4;
      else if (c >= 0xE0) len = 3;
      else if (c >= 0xC0) len = 2;
      if (cjk && c < 0x80)   // "+18%" no se parte
        while (i + len < word.size() && (unsigned char)word[i + len] < 0x80) ++len;
      if (i + len > word.size()) len = word.size() - i;
      const std::string ch = word.substr(i, len);
      const bool cierra = ch == "。" || ch == "、" || ch == "：" || ch == "！" || ch == "）" || ch == "ー";   // no empiezan linea
      if (!cierra && !cur.empty() && AnchoN(size, cur + ch) > maxw) {
        out.push_back(cur);
        cur.clear();
      }
      cur += ch;
      i += len;
    }
    line = cur;
    word.clear();
  };
  for (size_t i = 0; i < s.size(); ++i) {
    const bool num = i > 0 && i + 1 < s.size() && s[i - 1] >= '0' && s[i - 1] <= '9' &&
                     (s[i + 1] == '%' || (s[i + 1] == 's' && !(i + 2 < s.size() && s[i + 2] >= 'a' && s[i + 2] <= 'z')));
    if (s[i] == ' ' && !num) pushWord();   // "20 s" y "8 %" no se parten
    else word += s[i];
    if (word.ends_with("。") || word.ends_with("：") || word.ends_with("、") || word.ends_with("！")) pushWord();
  }
  pushWord();
  if (!line.empty()) out.push_back(line);
  return out;
}

// fondo nativo: heroe_pan_<fila> / heroe_esc_<fila> del propio juego, distinto por camino y acto
int FilaFondo(const std::string& camino, int acto) {
  int fila = 8;
  if (camino == "torre") fila = 8;
  else if (camino == "abismo") fila = 2;
  else if (camino == "supervivencia") fila = 4;
  else if (camino == "kumite") fila = 10;
  else if (camino == "kumite2") fila = 3;
  else if (camino == "semana") fila = 9;
  else if (camino == "simulacion") fila = 0;
  else if (camino == "torneo") fila = 11;
  return (fila + std::max(0, acto)) % 12;
}
void FondoCamino(ImDrawList* dl, const S::Area& a, const std::string& camino, int acto) {
  const int fila = FilaFondo(camino, acto);
  char pan[24], esc[24];
  std::snprintf(pan, sizeof pan, "heroe_pan_%d", fila);
  std::snprintf(esc, sizeof esc, "heroe_esc_%d", fila);
  const char* n = S::Img(pan) ? pan : (S::Img(esc) ? esc : (S::Img("heroe_kami") ? "heroe_kami" : "fondo_duelo"));
  const S::Imagen im = S::GuestImage(ImGui::GetIO());
  if (const S::Pic p = S::Img(n); p && n == pan) {   // solo es opaca arriba: debajo, su franja de suelo estirada (FondoPanoramica)
    S::DrawPic(dl, p, im.p0, im.p1, ImVec4(p.w * 0.48f, 112, p.w * 0.52f, 124));
    S::DrawPic(dl, p, im.p0, im.p1, ImVec4(0, 0, p.w, p.w * 9.0f / 16.0f));
    S::Sides(dl, a);
  } else {
    S::Backdrop(dl, a, n);
  }
  dl->AddRectFilled(im.p0, im.p1, IM_COL32(6, 16, 26, 150));
}
void FondoN(ImDrawList* dl, const S::Area& a) { FondoCamino(dl, a, g_e.camino, g_e.acto); }
void FondoKami(ImDrawList* dl, const S::Area& a) {
  const S::Imagen im = S::GuestImage(ImGui::GetIO());
  S::Backdrop(dl, a, S::Img("heroe_kami") ? "heroe_kami" : "fondo_duelo");
  dl->AddRectFilled(im.p0, im.p1, IM_COL32(6, 16, 26, 90));
}
void EstampaN(ImDrawList* dl, ImVec2 p0, ImVec2 p1, const std::string& camino) {
  const S::Pic p = S::Img(camino == "kami" ? "heroe_kami" : ("heroe_pan_" + Num(FilaFondo(camino, 0))).c_str());
  if (!p) return;
  const bool kami = camino == "kami";   // su dibujo ocupa 900x672 de 1024; las panoramicas solo son opacas arriba
  const float w = kami ? p.w * 900.0f / 1024.0f : float(p.w), h = kami ? w * 672.0f / 900.0f : w * 9.0f / 16.0f;
  const float alto = std::min(h, w * (p1.y - p0.y) / (p1.x - p0.x)), y0 = (h - alto) * (kami ? 0.18f : 0.5f);
  S::DrawPic(dl, p, p0, p1, ImVec4(0, y0, w, y0 + alto));
  dl->AddRect(p0, p1, IM_COL32(232, 140, 32, 255), 0, 0, (p1.y - p0.y) * 0.012f);
}
void CaraRedonda(ImDrawList* dl, ImVec2 c, float r, int id) {
  dl->AddCircleFilled(c, r, IM_COL32(16, 38, 58, 255), 48);
  if (const S::Pic cara = S::Img(("caras_cab/" + Num(id)).c_str()))
    dl->AddImageRounded(cara.tex, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, r);
  dl->AddCircle(c, r, IM_COL32(232, 140, 32, 255), 48, r * 0.06f);
}
void IconoCamino(ImDrawList* dl, ImVec2 c, float r, const std::string& camino) {   // la cara de quien manda en el camino
  static const std::map<std::string, int> k = {{"torre", 27}, {"abismo", 40}, {"supervivencia", 42}, {"kumite", 20}, {"kumite2", 33},
                                               {"semana", 36}, {"simulacion", 32}, {"torneo", 14}};
  const auto it = k.find(camino);
  CaraRedonda(dl, c, r, it == k.end() ? 0 : it->second);
}
void MarcoB3N(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s, ImU32 fill, ImU32 bord, bool sel = false) {
  const ImU32 bronce = sel ? IM_COL32(153, 89, 5, 255) : IM_COL32(110, 56, 8, 255);
  const float t = (sel ? 3.5f : 2.2f) * s;
  dl->AddRectFilled(p0, p1, fill, 0.0f);
  dl->AddRect(p0, p1, bronce, 0.0f, 0, t + 2.0f * s);
  dl->AddRect(p0, p1, bord, 0.0f, 0, t);
  const float k = (sel ? 9.5f : 7.5f) * s;
  for (const ImVec2 c : {ImVec2(p0.x, p0.y), ImVec2(p1.x, p0.y), ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y)}) {
    dl->AddRectFilled(ImVec2(c.x - k * 0.5f, c.y - k * 0.5f), ImVec2(c.x + k * 0.5f, c.y + k * 0.5f), bord, 0.0f);
    dl->AddRect(ImVec2(c.x - k * 0.5f, c.y - k * 0.5f), ImVec2(c.x + k * 0.5f, c.y + k * 0.5f), bronce, 0.0f, 0, 1.4f * s);
  }
}
void PanelN(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s, ImU32 fill = IM_COL32(20, 75, 100, 224),
            ImU32 bord = IM_COL32(211, 138, 26, 255)) {
  MarcoB3N(dl, p0, p1, s, fill, bord, false);
}
struct Lienzo {
  ImDrawList* dl;
  const S::Area& a;
  float u;
  ImVec2 P(float x, float y) const { return a.At(x * 1.25f - 200.0f, y * 1.25f); }
  float Z(float k) const { return k * 1.25f * a.s; }
  ImVec2 A(float x, float y) const { return a.At(x, y); }
};
void CaraN(ImDrawList* dl, const Lienzo& L, float cx, float cy, float r, int id) {
  dl->AddCircleFilled(L.P(cx, cy), r * L.u, IM_COL32(16, 38, 58, 255), 48);
  const S::Pic cara = S::Img(("caras_cab/" + Num(id)).c_str());
  if (cara) dl->AddImageRounded(cara.tex, L.P(cx - r, cy - r), L.P(cx + r, cy + r), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, r * L.u);
  dl->AddCircle(L.P(cx, cy), r * L.u, IM_COL32(232, 140, 32, 255), 48, 3.0f * L.u);
}

// Los luchadores añadidos traen el nombre en mayusculas ("ANDROIDE 15"): aqui van como los demas ("Androide 15").
std::string NombreRival(int id) {
  std::string s = Mod::Nombre(id);
  for (char c : s)
    if (c >= 'a' && c <= 'z') return s;
  for (size_t i = 0; i < s.size();) {
    size_t f = s.find(' ', i);
    if (f == std::string::npos) f = s.size();
    const std::string w = s.substr(i, f - i);
    if ((w.find_first_of("AEIOUY") != std::string::npos && w.find_first_not_of("IVX") != std::string::npos) || w.ends_with("."))   // "SSJ", "GT", "II" se quedan
      for (size_t k = i + ((unsigned char)s[i] == 0xC3 ? 2 : 1); k < f; ++k) {
        const unsigned char c = (unsigned char)s[k];
        if (c >= 'A' && c <= 'Z') s[k] = char(c + 32);
        else if ((unsigned char)s[k - 1] == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97) s[k] = char(c + 0x20);
      }
    i = f + 1;
  }
  return s;
}

const char* TipoNombre(int t) {
  switch (t) {
    case 0: return L7("Combate", "Fight", "Combat", "Kampf", "Scontro", "Combate", "戦闘");
    case 1: return L7("Élite", "Elite", "Élite", "Elite", "Élite", "Elite", "エリート");
    case 2: return L7("Jefe", "Boss", "Boss", "Boss", "Boss", "Chefe", "ボス");
    case 3: return L7("Evento", "Event", "Événement", "Ereignis", "Evento", "Evento", "イベント");
    case 4: return L7("Tienda", "Shop", "Boutique", "Laden", "Negozio", "Loja", "ショップ");
    default: return L7("Descanso", "Rest", "Repos", "Rast", "Riposo", "Descanso", "休息");
  }
}
const char* CategoriaNombre(int cat) {
  switch (cat) {
    case 0: return L7("Ki", "Ki", "Ki", "Ki", "Ki", "Ki", "気");
    case 1: return L7("Cuerpo", "Body", "Corps", "Körper", "Corpo", "Corpo", "体");
    case 2: return L7("Instinto", "Instinct", "Instinct", "Instinkt", "Istinto", "Instinto", "本能");
    default: return L7("Evolución", "Evolution", "Évolution", "Evolution", "Evoluzione", "Evolução", "進化");
  }
}
// Emblema de una carta: la esfera de cristal de su categoria y el icono de lo que la hace saltar. Todo del juego (native_ui).
struct IconoN { const char* img; float x0, y0, x1, y1; };
IconoN IconoDe(const std::string& efe) {
  static const IconoN corazon{"rogue_iconos", 3, 5, 46, 43}, puno{"rogue_iconos", 53, 4, 94, 43}, armadura{"rogue_iconos", 99, 2, 139, 44},
      duda{"rogue_iconos", 151, 2, 185, 46}, medicina{"rogue_iconos", 193, 0, 240, 47}, rafaga{"rogue_iconos", 1, 50, 47, 92},
      tope{"rogue_iconos", 48, 49, 95, 96}, guardia{"rogue_iconos", 98, 49, 142, 95}, figura{"rogue_iconos", 149, 52, 185, 94},
      sube{"rogue_iconos", 5, 101, 32, 140}, baja{"rogue_iconos", 41, 102, 68, 139}, ki{"rogue_iconos", 134, 101, 191, 139},
      espiral{"rogue_iconos", 195, 101, 224, 129}, reloj{"rogue_iconos", 6, 151, 41, 186}, capsula{"rogue_capsulas", 5, 78, 66, 139},
      dinero{"rogue_capsulas", 5, 150, 66, 211};
  static const std::map<std::string, IconoN> k = {
      {"golpe", puno}, {"racha", puno}, {"si_racha", puno}, {"rush", puno}, {"dano_hecho", puno}, {"dano_jefe", puno}, {"dano_elite", puno},
      {"tecnica", rafaga}, {"definitiva", tope}, {"si_killeno", tope}, {"hiper", tope}, {"si_hiper", tope}, {"ki", ki}, {"si_kibajo", ki},
      {"tele", espiral}, {"persecucion", espiral}, {"esquiva", espiral}, {"bloqueo", guardia}, {"golpeado", armadura}, {"si_escudo", armadura},
      {"inicio", armadura}, {"armadura_rota", armadura}, {"reloj", reloj}, {"calma", reloj}, {"si_prisa", reloj}, {"hueco", reloj},
      {"si_aire", figura}, {"forma", sube}, {"si_forma", sube}, {"fusion", sube}, {"mejorar", sube}, {"apuro", corazon},
      {"si_vidabaja", corazon}, {"si_vidaalta", corazon}, {"mitad", corazon}, {"vida_max", corazon}, {"cambio", reloj}, {"recupera", medicina}, {"cura", medicina},
      {"cura_jefe", medicina}, {"descanso", medicina}, {"capsula", capsula}, {"zeni", dinero}, {"precio", dinero}, {"quitar", baja}};
  static const std::map<std::string, IconoN> da = {{"ki", ki}, {"kirival", baja}, {"vida", corazon}, {"robo", corazon}, {"escudo", armadura},
      {"guardia", guardia}, {"aguante", guardia}, {"furia", puno}, {"fuerza", puno}, {"dano", rafaga}};
  if (efe == "definitiva>furia") return tope;   // cinturon de campeon: el MAX de la definitiva, no otro puno
  const size_t m = efe.find('>');
  if (m != std::string::npos)
    if (const auto d = da.find(efe.substr(m + 1)); d != da.end()) return d->second;
  const auto it = k.find(efe.substr(0, m));
  return it == k.end() ? duda : it->second;
}
void PonIcono(ImDrawList* dl, ImVec2 c, float r, const IconoN& i) {   // r = medio lado mayor
  const S::Pic p = S::Img(i.img);
  if (!p) return;
  const float w = i.x1 - i.x0, h = i.y1 - i.y0, k = r / std::max(w, h);
  dl->AddImage(p.tex, ImVec2(c.x - w * k, c.y - h * k), ImVec2(c.x + w * k, c.y + h * k), ImVec2(i.x0 / 256, i.y0 / 256), ImVec2(i.x1 / 256, i.y1 / 256));
}
void EmblemaN(ImDrawList* dl, ImVec2 c, float r, int cat, const std::string& efe) {
  static const char* const kEsfera[] = {"rogue_esfera_ki", "rogue_esfera_cuerpo", "rogue_esfera_instinto", "rogue_esfera_evo", "rogue_esfera_reliquia"};
  if (const S::Pic e = S::Img(kEsfera[std::clamp(cat, 0, 4)])) {
    dl->AddImage(e.tex, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), ImVec2(1 / 256.0f, 1 / 256.0f),
                 ImVec2(226 / 256.0f, 226 / 256.0f));   // la esfera no llena su textura
  } else {
    dl->AddCircleFilled(c, r, IM_COL32(40, 90, 130, 255), 40);
  }
  PonIcono(dl, c, r * 0.62f, IconoDe(efe));
}
// En la carta, abajo a la derecha del emblema: la jugada o el momento que la hace saltar.
void InsigniaN(ImDrawList* dl, ImVec2 c, float r, const std::string& efe) {
  const size_t m = efe.find('>');
  if (m == std::string::npos || efe.rfind("inicio", 0) == 0) return;
  const IconoN cu = IconoDe(efe.substr(0, m)), da = IconoDe(efe);
  if (cu.x0 == da.x0 && cu.y0 == da.y0) return;
  const ImVec2 q(c.x + r * 0.86f, c.y + r * 0.62f);
  dl->AddCircleFilled(q, r * 0.40f, IM_COL32(12, 28, 46, 255), 32);
  dl->AddCircle(q, r * 0.40f, IM_COL32(232, 140, 32, 255), 32, r * 0.04f);
  PonIcono(dl, q, r * 0.27f, cu);
}
// El texto con lo que la carta da de verdad a ese nivel: los numeros del texto son los de la ficha.
std::string TextoCarta(const CartaDef& d, int niv) {
  std::string s = S7(d.txt);
  size_t desde = 0;
  for (const auto& [efe, v] : {std::pair<const std::string&, int>(d.efe, d.val), std::pair<const std::string&, int>(d.efe2, d.val2)}) {
    const std::string a = Num(std::abs(v)), b = Num(std::abs(Escalar(efe, v, niv)));
    if (niv <= 0 || a == b) continue;
    const auto cifra = [&s](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
    for (size_t i = s.find(a, desde); i != std::string::npos; i = s.find(a, i + 1)) {
      if ((i > 0 && cifra(i - 1)) || cifra(i + a.size())) continue;
      s.replace(i, a.size(), b);
      desde = i + b.size();
      break;
    }
  }
  return s;
}
std::string NombreCarta(const CartaDef& d, int niv) { return S7(d.nom) + (niv == 1 ? " +" : niv >= 2 ? " ++" : ""); }
std::string RecompensaTxt(const Nodo& n) {
  if (n.tipo == 0) return L7("Premio: carta", "Reward: card", "Récompense : carte", "Belohnung: Karte", "Premio: carta",
                             "Prêmio: carta", "報酬：カード");
  if (n.tipo == 1) return L7("Premio: carta + reliquia", "Reward: card + relic", "Récompense : carte + relique",
                             "Belohnung: Karte + Reliquie", "Premio: carta + reliquia", "Prêmio: carta + relíquia",
                             "報酬：カード＋遺物");
  if (n.tipo == 2) return L7("Premio: reliquia + carta rara", "Reward: relic + rare card", "Récompense : relique + carte rare",
                             "Belohnung: Reliquie + seltene Karte", "Premio: reliquia + carta rara",
                             "Prêmio: relíquia + carta rara", "報酬：遺物＋レアカード");
  if (n.tipo == 3) return L7("Un encuentro sin pelea: tú decides qué arriesgas y qué te llevas", "An encounter without a fight: you decide what to risk and take",
                             "Une rencontre sans combat : à toi de choisir le risque et le gain", "Eine Begegnung ohne Kampf: Du entscheidest über Risiko und Gewinn",
                             "Un incontro senza lotta: decidi tu cosa rischiare e cosa prendere", "Um encontro sem luta: você decide o que arrisca e o que leva",
                             "戦いのない出会い：危険と報酬は選択次第");
  if (n.tipo == 4) return L7("Gasta tus Zenie antes de la próxima pelea", "Spend your Zenie before the next fight", "Dépense tes Zenie avant le prochain combat",
                             "Gib deine Zenie vor dem nächsten Kampf aus", "Spendi i tuoi Zenie prima della prossima lotta", "Gaste seus Zenie antes da próxima luta",
                             "次の戦いの前にゼニーを使おう");
  return L7("Curar o mejorar", "Heal or upgrade", "Soigner ou améliorer", "Heilen oder verbessern", "Curare o migliorare",
            "Curar ou melhorar", "回復か強化");
}
std::string RecompensaCorta(const Nodo& n) {
  if (n.tipo == 0) return L7("+ Carta", "+ Card", "+ Carte", "+ Karte", "+ Carta", "+ Carta", "＋カード");
  if (n.tipo == 1) return L7("+ Carta y reliquia", "+ Card & relic", "+ Carte et relique", "+ Karte & Reliquie", "+ Carta e reliquia",
                             "+ Carta e relíquia", "＋カードと遺物");
  if (n.tipo == 2) return L7("+ Reliquia y carta", "+ Relic & card", "+ Relique et carte", "+ Reliquie & Karte",
                             "+ Reliquia e carta", "+ Relíquia e carta", "＋遺物とカード");
  if (n.tipo == 3) return L7("Decidir", "Decide", "Décider", "Entscheiden", "Decidere", "Decidir", "決断");
  if (n.tipo == 4) return L7("Comprar", "Buy", "Acheter", "Kaufen", "Comprare", "Comprar", "買う");
  return L7("Curar / mejorar", "Heal / upgrade", "Soigner / améliorer", "Heilen / verbessern", "Curare / migliorare",
            "Curar / melhorar", "回復／強化");
}

void Estrellas(ImDrawList* dl, ImVec2 c, float r, int n, ImU32 col) {
  for (int i = 0; i < n; ++i) {
    const float dx = (float(i) - float(n - 1) * 0.5f) * 2.6f * r;
    dl->AddCircleFilled(ImVec2(c.x + dx, c.y), r, col, 12);
  }
}

void DibujarCarta(ImDrawList* dl, const Lienzo& L, float x0, float y0, float k, const CartaDef& d, int nivel, bool sel,
                  bool conPrecio = false, int precio = 0) {
  auto Q = [&](float px, float py) { return L.P(x0 + px * k, y0 + py * k); };
  const float z = L.Z(k);
  const ImU32 bord = sel ? IM_COL32(255, 208, 42, 255) : IM_COL32(211, 138, 26, 235);
  MarcoB3N(dl, Q(0, 0), Q(400, 560), z, sel ? IM_COL32(20, 75, 100, 248) : IM_COL32(14, 48, 72, 244), bord, sel);
  EmblemaN(dl, Q(200, 124), 74 * z, d.maldita ? 4 : d.cat, d.efe);
  InsigniaN(dl, Q(200, 124), 74 * z, d.efe);
  TxtL(dl, Q(26, 34), 22 * z, d.maldita ? L7("Maldición", "Curse", "Malédiction", "Fluch", "Maledizione", "Maldição", "呪い") : CategoriaNombre(d.cat),
       false, 170 * z);
  TxtC(dl, Q(200, 230), 38 * z, NombreCarta(d, nivel), true, 340 * z);
  Estrellas(dl, Q(200, 268), 6 * z, d.rareza, IM_COL32(255, 205, 60, 255));
  const std::string txt = TextoCarta(d, nivel);
  float esc = 1.24f;
  auto lineas = PartirN(txt, 30 * z * esc, 330 * z);
  while ((float(lineas.size()) * 38 * esc > 190 || (lineas.size() > 3 && esc > 1.0f)) && esc > 0.42f) {
    esc -= 0.06f;
    lineas = PartirN(txt, 30 * z * esc, 330 * z);
  }
  float y = 398 - 19 * esc * float(lineas.size() - 1);
  for (const std::string& l : lineas) {
    TxtC(dl, Q(200, y), 30 * z * esc, l, false, 338 * z);
    y += 38 * esc;
  }
  if (const int ya = CopiasEnMazo(g_e, d.id); ya > 0)
    TxtC(dl, Q(200, 520), 24 * z, std::string(L7("En tu mazo: ", "In your deck: ", "Dans ton deck : ", "Im Deck: ", "Nel tuo mazzo: ", "No seu baralho: ",
                                                 "デッキに ")) + Num(ya), true, 330 * z);
  if (conPrecio) TxtR(dl, Q(372, 48), 24 * z, Num(precio) + " Z", true, 120 * z);
}

void DibujarReliquia(ImDrawList* dl, const Lienzo& L, float x0, float y0, float k, const ReliquiaDef& r, bool sel,
                     bool conPrecio = false, int precio = 0) {
  auto Q = [&](float px, float py) { return L.P(x0 + px * k, y0 + py * k); };
  const float z = L.Z(k);
  const ImU32 bord = sel ? IM_COL32(255, 208, 42, 255) : IM_COL32(211, 138, 26, 235);
  MarcoB3N(dl, Q(0, 0), Q(400, 400), z, sel ? IM_COL32(20, 75, 100, 248) : IM_COL32(14, 48, 72, 244), bord, sel);
  EmblemaN(dl, Q(200, 92), 62 * z, 4, r.efe);
  InsigniaN(dl, Q(200, 92), 62 * z, r.efe);
  TxtC(dl, Q(200, 186), 34 * z, S7(r.nom), true, 350 * z);
  Estrellas(dl, Q(200, 222), 5.5f * z, r.rareza, IM_COL32(255, 205, 60, 255));
  auto lineas = PartirN(S7(r.txt), 24 * z, 330 * z);
  float esc = 1.0f;
  while (lineas.size() > 4 && esc > 0.42f) {
    esc -= 0.06f;
    lineas = PartirN(S7(r.txt), 24 * z * esc, 330 * z);
  }
  float y = 260;
  for (const std::string& l : lineas) {
    TxtC(dl, Q(200, y), 24 * z * esc, l, false, 338 * z);
    y += 31 * esc;
  }
  if (conPrecio) TxtR(dl, Q(372, 40), 24 * z, Num(precio) + " Z", true, 120 * z);
}

// ---- mapa ----
// Imagen redonda; uv0-uv1 = recorte cuadrado de la pieza.
void RedondoN(ImDrawList* dl, ImVec2 c, float r, const char* img, ImVec2 uv0 = {0, 0}, ImVec2 uv1 = {1, 1}, ImU32 tinte = IM_COL32_WHITE) {
  if (const S::Pic pic = S::Img(img))
    dl->AddImageRounded(pic.tex, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), uv0, uv1, tinte, r);
}
// Nodo del mapa: el retrato del rival, Bulma, el corazon o el "?" del Dragon Universe.
void NodoN(ImDrawList* dl, ImVec2 c, float r, const Nodo& n, bool apagado, ImU32 aro, float grosor, bool ficha = false) {
  const ImU32 t = apagado ? IM_COL32(120, 130, 145, 170) : IM_COL32_WHITE;
  const bool figura = ficha && n.tipo <= 2 && heroe_escena3d::RetratoB3(dl, {c.x - r, c.y - r}, {c.x + r, c.y + r}, n.rival, 0, -1, true, false);
  if (!figura) dl->AddCircleFilled(c, r, apagado ? IM_COL32(12, 26, 40, 220) : IM_COL32(20, 58, 92, 255), 48);
  if (n.tipo <= 2) { if (!figura) RedondoN(dl, c, r, ("caras_cab/" + Num(n.rival)).c_str(), {0, 0}, {1, 1}, t); }
  else if (n.tipo == 3) RedondoN(dl, c, r, "rogue_evento", {0.014f, 0.014f}, {0.877f, 0.875f}, t);
  else if (n.tipo == 4) RedondoN(dl, c, r, "hub/anfitrion_bulma", {0.0f, 0.057f}, {0.79f, 0.584f}, t);
  else PonIcono(dl, c, r * 0.62f, IconoDe("vida_max"));
  if (n.tipo == 5 && apagado) dl->AddCircleFilled(c, r, IM_COL32(12, 26, 40, 130), 48);
  if (n.tipo == 1) dl->AddCircle(c, r + 6 * grosor, IM_COL32(232, 140, 32, apagado ? 110 : 255), 48, 2.0f * grosor);
  dl->AddCircle(c, r, aro, 48, 3.0f * grosor);
  if (n.tipo == 2) RedondoN(dl, ImVec2(c.x + r * 0.72f, c.y - r * 0.72f), r * 0.42f, "retos/insignia_jefe", {0, 0}, {1, 1}, t);
}

void DibujarMapa(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  Camino c = CaminoDe(e.camino);
  const int total = TotalColumnas(c);
  const Plan p = HacerPlanActo(c, SemM(e), e.acto);
  const Totales tot = CalcularTotales(e);
  const std::vector<int> reach = Alcanzables(p, e);
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 38, 760, Mod::L(c.nombre[0].c_str(), c.nombre[1].c_str(), c.nombre[2].c_str(), c.nombre[3].c_str(),
                                         c.nombre[4].c_str()), 0.92f);
  const std::string sub = std::string(L7("Acto ", "Act ", "Acte ", "Akt ", "Atto ", "Ato ", "幕 ")) + Num(e.acto + 1) + "/" +
                          Num(NumActos(c)) + "     " + L7("Vida ", "Health ", "Vie ", "Leben ", "Vita ", "Vida ", "HP ") + Num(e.vida) + "/" +
                          Num(e.vida_max) + "     " + Num(e.zeni) + " Zenie     " +
                          L7("Mazo ", "Deck ", "Deck ", "Deck ", "Mazzo ", "Baralho ", "デッキ ") + Num(e.mazo.size()) + "     " +
                          L7("Reliquias ", "Relics ", "Reliques ", "Reliquien ", "Reliquie ", "Relíquias ", "遺物 ") + Num(e.reliquias.size());
  TxtC(dl, L.A(600, 82), 23 * a.s, sub, false, 1130 * a.s);
  PanelN(dl, L.A(20, 106), L.A(1180, 656), a.s, IM_COL32(8, 24, 36, 190));
  const float k = p.nCols <= 3 ? 1.6f : 1.0f;   // actos cortos (kumite, torneo): todo mas grande
  const float paso = p.nCols > 1 ? std::min(166.0f * k * k, 1020.0f / float(p.nCols - 1)) : 0;
  auto en = [&](int l, int s) {
    const int n = p.cols[size_t(l)].n;
    return ImVec2(600.0f + (float(l) - float(p.nCols - 1) * 0.5f) * paso, 370.0f + (float(s) - float(n - 1) * 0.5f) * std::min(132.0f * k, 440.0f / float(std::max(1, n - 1))));
  };
  auto P2 = [&](ImVec2 v) { return L.A(v.x, v.y); };
  auto radio = [k](int tipo) { return (tipo == 2 ? 50.0f : tipo == 1 ? 38.0f : 36.0f) * k; };
  auto alcanza = [&](int s) { return std::find(reach.begin(), reach.end(), s) != reach.end(); };
  for (int l = 0; l + 1 < p.nCols; ++l) {   // caminos
    const Plan::Col& c1 = p.cols[size_t(l)];
    const int hecha = l < e.piso && l < int(e.ruta.size()) ? e.ruta[size_t(l)] : -1;
    const int sig = l + 1 < e.piso && l + 1 < int(e.ruta.size()) ? e.ruta[size_t(l + 1)] : -1;
    for (int i = 0; i < c1.n; ++i)
      for (int j : c1.next[size_t(i)]) {
        const bool andado = i == hecha && j == sig;
        const bool ahora = i == hecha && l + 1 == e.piso;
        const ImVec2 q0 = P2(en(l, i)), q1 = P2(en(l + 1, j));
        dl->AddLine(q0, q1, IM_COL32(4, 12, 20, 200), 7 * a.s);
        dl->AddLine(q0, q1, andado ? IM_COL32(255, 200, 24, 255) : ahora ? IM_COL32(150, 215, 245, 255) : IM_COL32(96, 138, 170, l < e.piso ? 90 : 200),
                    (andado || ahora ? 4.0f : 2.5f) * a.s);
      }
  }
  for (int l = 0; l < p.nCols; ++l)
    for (int s = 0; s < p.cols[size_t(l)].n; ++s) {
      const bool actual = l == e.piso && alcanza(s), sel = actual && s == e.mapa_cursor;
      const bool elegido = l < e.piso && l < int(e.ruta.size()) && e.ruta[size_t(l)] == s;
      const bool apagado = l <= e.piso && !actual && !elegido;
      const Nodo nd = NodoDe(p, c, e, SemM(e), l, s, std::max(0, e.combates_ganados + std::max(0, l - e.piso)), total);
      const ImVec2 q = en(l, s), m = P2(q);
      const float r = radio(nd.tipo) * (sel ? 1.12f : 1.0f);
      if (sel) dl->AddCircle(m, (r + 9 + 2.5f * std::sin(float(ImGui::GetTime()) * 5)) * a.s, IM_COL32(255, 220, 90, 230), 48, 4 * a.s);
      NodoN(dl, m, r * a.s, nd, apagado,
            sel || elegido ? IM_COL32(255, 200, 24, 255) : actual ? IM_COL32(150, 215, 245, 255) : IM_COL32(86, 122, 150, apagado ? 130 : 255), a.s);
      const std::string et = nd.tipo == 2 && nd.jefeIdx >= 0 ? S7(g_jefes[size_t(nd.jefeIdx)].nom) : nd.tipo == 0 ? NombreRival(nd.rival) : std::string(TipoNombre(nd.tipo));
      if (!apagado) TxtC(dl, L.A(q.x, q.y + r + (nd.tipo == 1 ? 24 : 18) * (k > 1 ? 1.35f : 1.0f)), (k > 1 ? 26 : 19) * a.s, et, sel || nd.tipo == 2, (paso > 0 ? paso - 8 : 300) * a.s);
    }
  PanelN(dl, L.A(20, 668), L.A(1180, 842), a.s);
  if (e.piso < p.nCols && !reach.empty()) {
    const int cs = alcanza(e.mapa_cursor) ? e.mapa_cursor : reach[0];
    const Nodo nd = NodoDe(p, c, e, SemM(e), e.piso, cs, e.combates_ganados, total);
    NodoN(dl, L.A(106, 755), 62 * a.s, nd, false, IM_COL32(232, 140, 32, 255), a.s);
    std::string l1 = TipoNombre(nd.tipo), l2 = RecompensaTxt(nd);
    if (nd.tipo <= 2) {
      l1 += std::string(":  ") + NombreRival(nd.rival);
      l2 = std::string(L7("Vida ", "Health ", "Vie ", "Leben ", "Vita ", "Vida ", "HP ")) + Num(PeleaDe(nd, tot).vida) + "      " + l2;
    }
    TxtL(dl, L.A(196, 700), 28 * a.s, l1, true, 960 * a.s);
    TxtL(dl, L.A(196, 736), 23 * a.s, l2, false, 960 * a.s);
    float y = 768;
    if (nd.jefeIdx >= 0)
      for (const std::string& l : PartirN(S7(g_jefes[size_t(nd.jefeIdx)].regla), 21 * a.s, 940 * a.s)) {
        if (y > 800) break;
        TxtL(dl, L.A(196, y), 21 * a.s, l, true, 960 * a.s);
        y += 26;
      }
    std::string s4 = L7("Sellos:", "Seals:", "Sceaux :", "Siegel:", "Sigilli:", "Selos:", "印：");
    for (int k = 0; k < 4; ++k) s4 += std::string("   ") + CategoriaNombre(k) + " " + Num(tot.sellos[k]);
    s4 += std::string("        ") + L7("Cápsulas ", "Capsules ", "Capsules ", "Kapseln ", "Capsule ", "Cápsulas ", "カプセル ") +
          Num(std::min<int>(int(tot.caps.size()), kNCaps)) + "/7";
    TxtL(dl, L.A(196, 822), 20 * a.s, s4, false, 960 * a.s);
  } else {
    TxtC(dl, L.A(600, 755), 30 * a.s, L7("Camino completado", "Path complete", "Chemin terminé", "Weg geschafft", "Cammino completato",
                                         "Caminho concluído", "道のり完了"), true, 900 * a.s);
  }
  S::mode::Help(dl, a, {{"A", L7("Elegir", "Choose", "Choisir", "Wählen", "Scegli", "Escolher", "選ぶ")},
                        {"Y", L7("Mazo y reliquias", "Deck & relics", "Deck et reliques", "Deck & Reliquien", "Mazzo e reliquie",
                                "Baralho e relíquias", "デッキと遺物")},
                        {"B", L7("Guardar y salir", "Save and exit", "Sauver et quitter", "Speichern und raus", "Salva ed esci",
                                "Salvar e sair", "保存して終了")}});
}

// ---- aviso de combate (la regla del rival, a la vista antes de pelear) ----
void DibujarBrief(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  Camino c = CaminoDe(e.camino);
  const int total = TotalColumnas(c);
  const int f = e.combates_ganados;
  if (f >= int(e.pelea_col.size()) || f >= int(e.pelea_slot.size())) return;
  const int colG = e.pelea_col[size_t(f)];
  const Plan p = HacerPlanActo(c, SemM(e), colG / LargoActo(c));
  const int local = colG % LargoActo(c);
  if (local >= p.nCols) return;
  const Nodo nd = NodoDe(p, c, e, SemM(e), local, e.pelea_slot[size_t(f)], f, total);
  const Totales tot = CalcularTotales(e);
  const JefeDef* j = nd.jefeIdx >= 0 ? &g_jefes[size_t(nd.jefeIdx)] : nullptr;
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 44, 720, TipoNombre(nd.tipo), 0.98f);
  const std::string sub = std::string(Mod::L(c.nombre[0].c_str(), c.nombre[1].c_str(), c.nombre[2].c_str(), c.nombre[3].c_str(),
                                          c.nombre[4].c_str())) +
                          "     " + L7("Acto ", "Act ", "Acte ", "Akt ", "Atto ", "Ato ", "幕 ") + Num(e.acto + 1) + "     " +
                          L7("Pelea ", "Fight ", "Combat ", "Kampf ", "Scontro ", "Combate ", "戦闘 ") + Num(f + 1);
  TxtC(dl, L.A(600, 90), 23 * a.s, sub, false, 1000 * a.s);
  NodoN(dl, L.P(300, 320), 118 * L.u, nd, false, IM_COL32(232, 140, 32, 255), a.s * 1.5f, true);
  TxtC(dl, L.P(300, 478), 42 * L.u, NombreRival(nd.rival), true, 360 * L.u);
  TxtC(dl, L.P(300, 522), 24 * L.u, std::string(L7("Vida ", "Health ", "Vie ", "Leben ", "Vita ", "Vida ", "HP ")) + Num(PeleaDe(nd, tot).vida),
       false, 320 * L.u);

  PanelN(dl, L.P(510, 140), L.P(1160, 640), a.s);
  float y = 180;
  auto linea = [&](const std::string& s, bool gold, float size) {
    for (const std::string& l : PartirN(s, size * L.u, 590 * L.u)) {
      TxtL(dl, L.P(538, y), size * L.u, l, gold, 600 * L.u);
      y += size + 8;
    }
    y += 10;
  };
  if (j) {
    linea(S7(j->nom), true, 30);
    linea(S7(j->regla), false, 23);
    if (const std::string como = S7(j->como); !como.empty()) linea(como, true, 23);
  }
  if (c.maldicion == "semana") {
    const Maldicion m = MaldicionSemana();
    linea(std::string(L7("Regla de la semana: ", "Weekly rule: ", "Règle de la semaine : ", "Wochenregel: ", "Regola settimanale: ",
                         "Regra da semana: ", "今週のルール：")) + Mod::L(m.nombre[0].c_str(), m.nombre[1].c_str(), m.nombre[2].c_str(),
                                                                               m.nombre[3].c_str(), m.nombre[4].c_str()), false, 23);
  } else if (const Maldicion m = ReglaTramoN(c, f); !m.id.empty()) {
    linea(Mod::L(m.nombre[0].c_str(), m.nombre[1].c_str(), m.nombre[2].c_str(), m.nombre[3].c_str(), m.nombre[4].c_str()), false, 23);
  }
  if (nd.tiempo > 0)
    linea(std::string(L7("Tiempo límite: ", "Time limit: ", "Temps limite : ", "Zeitlimit: ", "Tempo limite: ", "Tempo limite: ",
                         "制限時間：")) + Num(nd.tiempo) + " s", false, 23);
  if (nd.regen > 0)
    linea(std::string(L7("El rival se regenera: ", "Rival regenerates: ", "Le rival se régénère : ", "Gegner regeneriert: ",
                         "Il rivale si rigenera: ", "O rival regenera: ", "敵が回復：")) + Num(nd.regen) + "/s", false, 23);
  linea(RecompensaTxt(nd), true, 23);
  // tus jugadas: cartas y reliquias que saltan en la pelea, lo ultimo que has cogido primero
  {
    std::vector<std::pair<std::string, std::string>> jug;
    const auto pon = [&jug](const std::string& nom, const std::string& txt, const std::string& e1, const std::string& e2) {
      if (e1.find('>') == std::string::npos && e2.find('>') == std::string::npos) return;
      for (const auto& x : jug) if (x.first == nom) return;
      jug.emplace_back(nom, txt);
    };
    for (size_t i = e.mazo.size(); i-- > 0;)
      if (const CartaDef* d = CartaDe(e.mazo[i].id)) pon(NombreCarta(*d, e.mazo[i].niv), TextoCarta(*d, e.mazo[i].niv), d->efe, d->efe2);
    for (size_t i = e.reliquias.size(); i-- > 0;)
      if (const ReliquiaDef* r = ReliquiaDe(e.reliquias[i])) pon(S7(r->nom), S7(r->txt), r->efe, r->efe2);
    if (!jug.empty()) {
      dl->AddLine(L.P(538, y - 8), L.P(1132, y - 8), IM_COL32(90, 160, 200, 180), 1.5f * L.u);
      y += 12;
      TxtL(dl, L.P(538, y), 23 * L.u, L7("Tus jugadas", "Your moves", "Tes atouts", "Deine Trümpfe", "Le tue mosse", "Suas jogadas", "あなたの技"), true, 590 * L.u);
      y += 30;
      float tj = 26, alto = 0;   // letra grande si cabe todo
      for (const auto& x : jug) alto += 4 + 31 * float(PartirN(x.first + ":  " + x.second, tj * L.u, 590 * L.u).size());
      if (y + alto > 596) tj = 20;
      const float renglon = tj + 5;
      size_t k = 0;
      for (; k < jug.size(); ++k) {
        const auto ls = PartirN(jug[k].first + ":  " + jug[k].second, tj * L.u, 590 * L.u);
        if (y + renglon * float(ls.size()) > (k + 1 < jug.size() ? 572 : 596)) break;
        for (const std::string& l : ls) {
          TxtL(dl, L.P(538, y), tj * L.u, l, false, 600 * L.u);
          y += renglon;
        }
        y += 4;
      }
      if (k < jug.size())
        TxtL(dl, L.P(538, y), tj * L.u, "+" + Num(int(jug.size() - k)) + L7(" más en tu mazo", " more in your deck", " de plus dans ton deck",
                                              " weitere im Deck", " altre nel mazzo", " mais no baralho", " デッキ内"), false, 600 * L.u);
    }
  }
  // lo que llevas puesto: solo lo que cambia la pelea
  const Mod::Reglas g = ReglasDelNodo(f);
  std::string st;
  auto mas = [&st](const std::string& s) { st += (st.empty() ? "" : "     ") + s; };
  if (g.dano_hecho != 100)
    mas(std::string(L7("Daño ", "Damage ", "Dégâts ", "Schaden ", "Danni ", "Dano ", "攻撃 ")) + (g.dano_hecho > 100 ? "+" : "") + Num(g.dano_hecho - 100) + " %");
  if (g.dano_recibido != 100)
    mas(std::string(L7("Daño recibido ", "Damage taken ", "Dégâts subis ", "Erlittener Schaden ", "Danni subiti ", "Dano recebido ",
                       "被ダメージ ")) + (g.dano_recibido > 100 ? "+" : "") + Num(g.dano_recibido - 100) + " %");
  if (g.ki_drena != 0) mas("Ki " + std::string(g.ki_drena < 0 ? "+" : "") + Num(-g.ki_drena) + " %/s");
  if (g.ncaps > 0)
    mas(std::string(L7("Cápsulas ", "Capsules ", "Capsules ", "Kapseln ", "Capsule ", "Cápsulas ", "カプセル ")) + Num(g.ncaps) + "/7");
  if (!st.empty()) TxtL(dl, L.P(538, 612), 21 * L.u, st, false, 600 * L.u);
  S::mode::Help(dl, a, {{"A", L7("Luchar", "Fight", "Combattre", "Kämpfen", "Combatti", "Lutar", "戦う")},
                        {"Y", L7("Mazo", "Deck", "Deck", "Deck", "Mazzo", "Baralho", "デッキ")},
                        {"B", L7("Guardar y salir", "Save and exit", "Sauver et quitter", "Speichern und raus", "Salva ed esci",
                                "Salvar e sair", "保存して終了")}});
}

// ---- recompensas ----
void DibujarPremioCarta(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 760, L7("Elige una carta", "Choose a card", "Choisis une carte", "Wähle eine Karte",
                                       "Scegli una carta", "Escolha uma carta", "カードを選ぶ"), 0.95f);
  const std::string sub = std::string(L7("Acto ", "Act ", "Acte ", "Akt ", "Atto ", "Ato ", "幕 ")) + Num(e.piso ? e.acto + 1 : e.acto) + "  -  " +   // piso 0 = acaba de caer el jefe del acto anterior
                          L7("Piso ", "Floor ", "Étage ", "Etage ", "Piano ", "Andar ", "階層 ") + Num(e.piso ? e.piso : LargoActo(CaminoDe(e.camino))) + "   -   " +
                          L7("Vida ", "Health ", "Vie ", "Leben ", "Vita ", "Vida ", "HP ") + Num(e.vida) + " / " + Num(e.vida_max) +
                          "   -   " + Num(e.zeni) + " Z";
  TxtC(dl, L.A(600, 86), 24 * a.s, sub, true, 1060 * a.s);
  const int n = int(e.oferta_cartas.size());
  e.premio_cursor = std::clamp(e.premio_cursor, 0, std::max(0, n - 1));
  for (int i = 0; i < n; ++i) {
    const CartaDef* d = CartaDe(e.oferta_cartas[size_t(i)]);
    if (!d) continue;
    const bool sel = i == e.premio_cursor;
    const float k = sel ? 0.80f : 0.74f;
    const float x0 = 640 + (float(i) - float(n - 1) * 0.5f) * 340 - 200 * k;
    const float y0 = 336 - 280 * k;
    DibujarCarta(dl, L, x0, y0, k, *d, 0, sel);
  }
  const std::string cam = std::string(L7("Cambiar las 3", "Reroll all 3", "Changer les 3", "Alle 3 tauschen", "Cambia le 3", "Trocar as 3",
                                         "3枚引き直す")) + " (" + Num(e.premio_rerolls) + ")";
  const std::string sal = std::string(L7("Saltar: +", "Skip: +", "Passer : +", "Auslassen: +", "Salta: +", "Pular: +", "スキップ：HP+")) +
                          Num(10 + SaltoExtra()) + L7(" % vida", "% health", " % vie", " % Leben", "% vita", "% vida", "%");
  S::mode::Help(dl, a, {{"A", L7("Elegir", "Choose", "Choisir", "Wählen", "Scegli", "Escolher", "選ぶ")},
                        {"X", cam.c_str()},
                        {"Y", sal.c_str()}});
}
void DibujarPremioReliquia(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 760, L7("Elige una reliquia", "Choose a relic", "Choisis une relique", "Wähle eine Reliquie",
                                       "Scegli una reliquia", "Escolha uma relíquia", "遺物を選ぶ"), 0.95f);
  const int n = int(e.oferta_reliquias.size());
  e.premio_cursor = std::clamp(e.premio_cursor, 0, std::max(0, n - 1));
  for (int i = 0; i < n; ++i) {
    const ReliquiaDef* r = ReliquiaDe(e.oferta_reliquias[size_t(i)]);
    if (!r) continue;
    const bool sel = i == e.premio_cursor;
    const float k = sel ? 0.92f : 0.84f;
    const float x0 = 640 + (float(i) - float(n - 1) * 0.5f) * 380 - 200 * k;
    const float y0 = 350 - 200 * k;
    DibujarReliquia(dl, L, x0, y0, k, *r, sel);
  }
  S::mode::Help(dl, a, {{"A", L7("Elegir", "Choose", "Choisir", "Wählen", "Scegli", "Escolher", "選ぶ")},
                        {"Y", L7("Saltar: +60 Zenie", "Skip: +60 Zeni", "Passer : +60 Zenie", "Auslassen: +60 Zeni",
                                "Salta: +60 Zenie", "Pular: +60 Zenie", "スキップ：ゼニー+60")}});
}

// ---- evento ----
std::string TextoEfecto(const std::string& efe, int val) {
  if (efe == "curar") return std::string(L7("Cura +", "Heals +", "Soigne +", "Heilt +", "Cura +", "Cura +", "HP+")) + Num(val);
  if (efe == "vida_max") return "+" + Num(val) + L7(" vida máxima", " max health", " vie max", " max. Leben", " vita max", " vida máx", " 最大HP");
  if (efe == "vida_menos") return "-" + Num(val) + L7(" vida", " health", " vie", " Leben", " vita", " vida", " HP");
  if (efe == "zeni") return "+" + Num(val) + " Zenie";
  if (efe == "cambio") return "+" + Num(val) + L7(" cambios de oferta", " offer rerolls", " changements d'offre", " Angebotswechsel",
                                                  " cambi di offerta", " trocas de oferta", " 引き直し");
  if (efe == "carta") return L7("Carta aleatoria añadida", "Random card added", "Carte aléatoire ajoutée", "Zufallskarte hinzugefügt",
                                "Carta casuale aggiunta", "Carta aleatória adicionada", "ランダムなカードを追加");
  if (efe == "reliquia") return L7("Reliquia aleatoria obtenida", "Random relic gained", "Relique aléatoire obtenue",
                                   "Zufällige Reliquie erhalten", "Reliquia casuale ottenuta", "Relíquia aleatória obtida",
                                   "ランダムな遺物を獲得");
  if (efe == "pacto") return L7("Pacto aleatorio firmado", "Random pact signed", "Pacte aléatoire signé", "Zufälliger Pakt geschlossen",
                                "Patto casuale firmato", "Pacto aleatório assinado", "ランダムな契約を結んだ");
  if (efe == "maldicion") return L7("Maldición añadida al mazo", "Curse added to deck", "Malédiction ajoutée au deck",
                                    "Fluch ins Deck gelegt", "Maledizione aggiunta al mazzo", "Maldição adicionada ao baralho",
                                    "呪いをデッキに追加");
  if (efe == "mejorar") return L7("Elige una carta para mejorar", "Choose a card to upgrade", "Choisis une carte à améliorer",
                                  "Karte zum Verbessern wählen", "Scegli una carta da migliorare", "Escolha uma carta para melhorar",
                                  "強化するカードを選ぶ");
  if (efe == "quitar") return L7("Elige una carta para quitar", "Choose a card to remove", "Choisis une carte à retirer",
                                 "Karte zum Entfernen wählen", "Scegli una carta da rimuovere", "Escolha uma carta para remover",
                                 "削除するカードを選ぶ");
  return L7("Nada ocurre", "Nothing happens", "Rien ne se passe", "Nichts geschieht", "Non succede nulla", "Nada acontece",
            "何も起こらない");
}

struct Dado { std::string nom, txt, efe; int cat = -1; } g_dado;   // lo que ha dado el evento a la vista
void AplicarOpcionEvento(EstadoN& e, const OpcionEv& op, int* vida, int* vida_max) {
  const std::string& f = op.efe;
  const int v = op.val;
  g_dado = {};
  const auto carta = [](const std::string& id) {
    if (const CartaDef* d = CartaDe(id)) g_dado = {S7(d->nom), S7(d->txt), d->efe, d->maldita ? 4 : d->cat};
  };
  if (f == "curar") *vida = std::clamp(*vida + v, 1, *vida_max);
  else if (f == "vida_max") {
    *vida_max = std::clamp(*vida_max + v, 500, kNTopeVida);
    *vida = std::clamp(*vida + std::max(0, v), 1, *vida_max);
  } else if (f == "vida_menos") *vida = std::clamp(*vida - v, 1, *vida_max);
  else if (f == "zeni") e.zeni = std::max(0, e.zeni + v);
  else if (f == "cambio") e.cambios_extra += v;
  else if (f == "carta") {
    const std::string id = CartaAleatoria(e, 7000 + (e.acto * 7 + e.piso) * 13 + e.evento);
    if (!id.empty()) DarCarta(e, id, vida, vida_max), carta(id);
  } else if (f == "reliquia") {
    const std::string id = ReliquiaAleatoria(e, 7100 + (e.acto * 7 + e.piso) * 13 + e.evento);
    if (!id.empty()) DarReliquia(e, id, vida, vida_max);
    if (const ReliquiaDef* r = ReliquiaDe(id)) g_dado = {S7(r->nom), S7(r->txt), r->efe, 4};
  } else if (f == "pacto") {
    const std::string id = PactoAleatorio(e, 7200 + (e.acto * 7 + e.piso) * 13 + e.evento);
    if (!id.empty()) DarPacto(e, id, vida, vida_max);
    if (const PactoDef* q = PactoDe(id)) g_dado = {S7(q->nom), S7(q->txt), q->efe, 4};
  } else if (f == "maldicion") {
    const std::string id = MaldicionAleatoria(e, 7300 + (e.acto * 7 + e.piso) * 13 + e.evento);
    if (!id.empty()) DarCarta(e, id, vida, vida_max), carta(id);
  }
  e.vida = *vida;
  e.vida_max = *vida_max;
}

void DibujarEvento(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  if (e.evento < 0 || e.evento >= int(g_eventos.size())) return;
  const EventoDef& ev = g_eventos[size_t(e.evento)];
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 800, S7(ev.tit).c_str(), 0.95f);
  CaraN(dl, L, 236, 286, 92, ev.pj);
  PanelN(dl, L.P(368, 148), L.P(1166, 330), a.s);
  {
    float y = 186;
    const float size = 23 * L.u;
    for (const std::string& l : PartirN(S7(ev.tex), size, 740 * L.u)) {
      TxtL(dl, L.P(396, y), size, l, false, 750 * L.u);
      y += 34;
    }
  }
  const int no = int(ev.ops.size());
  e.evento_cursor = std::clamp(e.evento_cursor, 0, std::max(0, no - 1));
  if (e.evento_res < 0) {
    PanelN(dl, L.P(368, 356), L.P(1166, 356 + 74 + 62 * no), a.s, IM_COL32(8, 24, 36, 225), IM_COL32(90, 160, 200, 180));
    for (int i = 0; i < no; ++i) {
      const float y = 356 + 38 + 62 * i;
      const bool sel = i == e.evento_cursor;
      if (sel) {
        dl->AddRectFilled(L.P(384, y - 22), L.P(1150, y + 24), IM_COL32(60, 110, 150, 230), 8 * L.u);
        dl->AddRect(L.P(384, y - 22), L.P(1150, y + 24), IM_COL32(255, 200, 24, 255), 8 * L.u, 0, 2.5f * L.u);
      }
      TxtL(dl, L.P(404, y), 23 * L.u, S7(ev.ops[size_t(i)].texto), sel, 720 * L.u);
    }
    S::mode::Help(dl, a, {{"A", L7("Elegir", "Choose", "Choisir", "Wählen", "Scegli", "Escolher", "選ぶ")}});
  } else {
    PanelN(dl, L.P(368, 356), L.P(1166, 476), a.s, IM_COL32(8, 24, 36, 225), IM_COL32(232, 140, 32, 255));
    TxtL(dl, L.P(396, 394), 25 * L.u, TextoEfecto(ev.ops[size_t(e.evento_res)].efe, ev.ops[size_t(e.evento_res)].val), true, 740 * L.u);
    if (g_dado.cat < 0) {
      TxtL(dl, L.P(396, 434), 21 * L.u, S7(ev.ops[size_t(e.evento_res)].texto), false, 740 * L.u);
    } else {
      PanelN(dl, L.P(368, 492), L.P(1166, 640), a.s, IM_COL32(8, 24, 36, 225), IM_COL32(255, 200, 24, 255));
      EmblemaN(dl, L.P(438, 566), 48 * L.u, g_dado.cat, g_dado.efe);
      TxtL(dl, L.P(508, 528), 28 * L.u, g_dado.nom, true, 640 * L.u);
      float y = 568;
      for (const std::string& l : PartirN(g_dado.txt, 21 * L.u, 630 * L.u)) {
        TxtL(dl, L.P(508, y), 21 * L.u, l, false, 640 * L.u);
        y += 28;
      }
    }
    S::mode::Help(dl, a, {{"A", L7("Continuar", "Continue", "Continuer", "Weiter", "Continua", "Continuar", "続ける")}});
  }
}

// ---- tienda ----
void AbrirTienda(EstadoN& e) {
  const Totales tot = CalcularTotales(e);
  const int pct = std::clamp(100 + tot.precio, 30, 250);
  e.tienda_cartas = OfertaCartas(e, 6000 + (e.acto * 7 + e.piso) * 29, 3, 0);
  e.tienda_precios.clear();
  e.tienda_vendida.assign(e.tienda_cartas.size(), 0);
  for (const std::string& id : e.tienda_cartas) {
    const CartaDef* d = CartaDe(id);
    int pr = d ? d->precio : 60;
    pr = std::max(5, pr * pct / 100);
    e.tienda_precios.push_back(pr);
  }
  const std::vector<std::string> rel = OfertaReliquias(e, 6100 + (e.acto * 7 + e.piso) * 31, 1);
  e.tienda_rel = rel.empty() ? std::string() : rel[0];
  e.tienda_rel_precio = 0;
  if (!e.tienda_rel.empty()) {
    const ReliquiaDef* r = ReliquiaDe(e.tienda_rel);
    const int base = r ? (r->rareza == 1 ? 120 : r->rareza == 2 ? 170 : 230) : 150;
    e.tienda_rel_precio = std::max(10, base * pct / 100);
  }
  e.tienda_rel_vendida = false;
  e.tienda_borrar_precio = std::max(20, 80 * pct / 100);
  e.tienda_quitar_usado = false;
  e.tienda_cursor = 0;
  e.fase = 4;
  REXLOG_INFO("dbz3 rogue: rework: tienda abierta ({} cartas, reliquia {}, quitar {} Zenie)", e.tienda_cartas.size(),
              e.tienda_rel.empty() ? std::string("ninguna") : e.tienda_rel, e.tienda_borrar_precio);
}

void DibujarTienda(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 700, L7("Tienda", "Shop", "Boutique", "Laden", "Negozio", "Loja", "ショップ"), 0.95f);
  TxtC(dl, L.A(600, 84), 22 * a.s, std::string(L7("Zenie de partida: ", "Run Zeni: ", "Zenie de partie : ", "Lauf-Zeni: ",
                                                  "Zenie di partita: ", "Zenie de partida: ", "所持ゼニー：")) + Num(e.zeni), true, 800 * a.s);
  const int nCart = int(e.tienda_cartas.size());
  const int n = nCart + 2;
  e.tienda_cursor = std::clamp(e.tienda_cursor, 0, n - 1);
  std::string nomSel, detSel;
  int catSel = 4;
  std::string efeSel = "quitar";
  for (int i = 0; i < n; ++i) {
    const bool sel = i == e.tienda_cursor;
    const float k = sel ? 0.60f : 0.55f;
    const float x0 = 640 + (float(i) - float(n - 1) * 0.5f) * 240 - 200 * k, y0 = 290 - 280 * k;
    std::string nom, det, efe = "quitar";
    int precio = 0, cat = 4;
    bool vendido = false;
    if (i < nCart) {
      const CartaDef* d = CartaDe(e.tienda_cartas[size_t(i)]);
      if (!d) continue;
      nom = S7(d->nom), det = S7(d->txt), efe = d->efe, cat = d->maldita ? 4 : d->cat;
      precio = e.tienda_precios[size_t(i)];
      vendido = e.tienda_vendida[size_t(i)] != 0;
    } else if (i == nCart) {
      const ReliquiaDef* r = ReliquiaDe(e.tienda_rel);
      nom = r ? S7(r->nom) : L7("Reliquia agotada", "No relic", "Aucune relique", "Keine Reliquie", "Nessuna reliquia", "Sem relíquia", "遺物なし");
      det = r ? S7(r->txt) : L7("No quedan reliquias", "No relics left", "Plus de reliques", "Keine Reliquien mehr", "Nessuna reliquia",
                                "Sem relíquias", "遺物は残っていない");
      if (r) efe = r->efe;
      precio = e.tienda_rel_precio;
      vendido = e.tienda_rel_vendida || !r;
    } else {
      nom = L7("Quitar una carta", "Remove a card", "Retirer une carte", "Karte entfernen", "Rimuovi una carta", "Remover uma carta", "カードを削除");
      det = L7("Quita una carta de tu mazo para siempre (una vez por tienda).", "Remove a card from your deck forever (once per shop).",
               "Retire une carte de ton deck pour toujours (une fois par boutique).", "Entfernt eine Karte dauerhaft aus deinem Deck (einmal pro Laden).",
               "Rimuovi una carta dal mazzo per sempre (una volta per negozio).", "Remova uma carta do baralho para sempre (uma vez por loja).",
               "デッキからカードを1枚永久に削除（ショップごとに1回）。");
      precio = e.tienda_borrar_precio;
      vendido = e.tienda_quitar_usado;
    }
    auto Q = [&](float px, float py) { return L.P(x0 + px * k, y0 + py * k); };
    const float z = L.Z(k);
    MarcoB3N(dl, Q(0, 0), Q(400, 560), z, sel ? IM_COL32(20, 75, 100, 248) : IM_COL32(14, 48, 72, 244),
             sel ? IM_COL32(255, 208, 42, 255) : IM_COL32(211, 138, 26, 235), sel);
    TxtC(dl, Q(200, 40), 30 * z, i < nCart ? CategoriaNombre(cat) : i == nCart ? L7("Reliquia", "Relic", "Relique", "Reliquie", "Reliquia", "Relíquia", "遺物")
                                                                              : L7("Servicio", "Service", "Service", "Dienst", "Servizio", "Serviço", "サービス"),
         false, 340 * z);
    EmblemaN(dl, Q(200, 190), 104 * z, cat, efe);
    float y = 348;
    for (const std::string& l : PartirN(nom, 40 * z, 340 * z)) {
      TxtC(dl, Q(200, y), 40 * z, l, true, 350 * z);
      y += 46;
    }
    dl->AddLine(Q(40, 462), Q(360, 462), IM_COL32(90, 160, 200, 160), 2 * z);
    if (vendido) dl->AddRectFilled(Q(0, 0), Q(400, 560), IM_COL32(6, 14, 22, 170), 0.0f);
    TxtC(dl, Q(200, 510), 42 * z, vendido ? std::string(L7("vendido", "sold", "vendu", "verkauft", "venduto", "vendido", "売約済")) : Num(precio) + " Z",
         !vendido && e.zeni >= precio, 340 * z);
    if (sel) nomSel = nom, detSel = det, catSel = cat, efeSel = efe;
  }
  PanelN(dl, L.P(50, 480), L.P(1230, 650), a.s);
  Nodo bulma;
  bulma.tipo = 4;
  NodoN(dl, L.P(142, 565), 64 * L.u, bulma, false, IM_COL32(232, 140, 32, 255), a.s);
  EmblemaN(dl, L.P(262, 565), 36 * L.u, catSel, efeSel);
  TxtL(dl, L.P(322, 524), 30 * L.u, nomSel, true, 880 * L.u);
  {
    float yy = 566;
    for (const std::string& l : PartirN(detSel, 23 * L.u, 870 * L.u)) {
      TxtL(dl, L.P(322, yy), 23 * L.u, l, false, 880 * L.u);
      yy += 32;
    }
  }
  S::mode::Help(dl, a, {{"A", L7("Comprar", "Buy", "Acheter", "Kaufen", "Comprare", "Comprar", "買う")},
                        {"B", L7("Salir", "Leave", "Sortir", "Verlassen", "Esci", "Sair", "出る")}});
}

// ---- descanso y seleccion de cartas ----
void AbrirSeleccion(EstadoN& e, int modo, int volver) {
  e.sel_modo = modo;
  e.sel_cursor = 0;
  e.sel_a = -1;
  e.sel_volver = volver;
  e.sel_pagina = 0;
  e.fase = 6;
}
std::vector<int> IndicesSeleccion(const EstadoN& e) {
  std::vector<int> v;
  if (e.sel_modo == 4 && (e.sel_a < 0 || size_t(e.sel_a) >= e.mazo.size())) return v;
  for (size_t i = 0; i < e.mazo.size(); ++i) {
    const CartaDef* d = CartaDe(e.mazo[i].id);
    if (!d) continue;
    if (e.sel_modo == 1 || e.sel_modo == 2 || e.sel_modo == 3) {
      if (e.sel_modo == 2 && e.mazo.size() <= 1) continue;
      if ((e.sel_modo == 1 || e.sel_modo == 3) && (e.mazo[i].niv >= 2 || !Mejorable(*d))) continue;
      v.push_back(int(i));
    } else if (e.sel_modo == 4) {
      if (int(i) == e.sel_a || e.mazo[i].niv >= 2) continue;
      const CartaDef* a = CartaDe(e.mazo[size_t(e.sel_a)].id);
      if (a && d->cat != a->cat) continue;
      v.push_back(int(i));
    }
  }
  return v;
}

void DibujarDescanso(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 760, L7("Descanso", "Rest", "Repos", "Rast", "Riposo", "Descanso", "休息"), 0.95f);
  const Totales tot = CalcularTotales(e);
  TxtC(dl, L.A(600, 84), 22 * a.s, std::string(L7("Vida ", "Health ", "Vie ", "Leben ", "Vita ", "Vida ", "HP ")) + Num(e.vida) + " / " +
                                              Num(e.vida_max), false, 800 * a.s);
  const int pct = 30 + std::max(0, tot.descanso);
  std::string pactoTxt = L7("Sin pacto disponible", "No pact available", "Aucun pacte disponible", "Kein Pakt verfügbar",
                            "Nessun patto disponibile", "Sem pacto disponível", "契約なし");
  std::string pactoQue;
  if (e.pacto_ofrecido >= 0 && e.pacto_ofrecido < int(g_pactos.size())) {
    const PactoDef& p = g_pactos[size_t(e.pacto_ofrecido)];
    pactoTxt = std::string(L7("Pacto: ", "Pact: ", "Pacte : ", "Pakt: ", "Patto: ", "Pacto: ", "契約：")) + S7(p.nom);
    pactoQue = S7(p.txt);
  }
  const std::pair<std::string, std::string> opciones[] = {
      {std::string(L7("Descansar: +", "Rest: +", "Se reposer : +", "Ausruhen: +", "Riposare: +", "Descansar: +", "休む：HP+")) + Num(pct) + "%",
       L7("Recupera vida según tu vida máxima.", "Heal a share of your max health.", "Soigne une part de ta vie max.",
          "Heilt einen Teil deines max. Lebens.", "Cura una parte della vita massima.", "Cura parte da vida máxima.",
          "最大HPの割合で回復。")},
      {std::string(L7("Mejorar una carta (+)", "Upgrade a card (+)", "Améliorer une carte (+)", "Karte verbessern (+)",
                      "Migliora una carta (+)", "Melhorar uma carta (+)", "カードを強化 (+)")),
       L7("Sube una carta de nivel hasta ++.", "Raises a card up to ++.", "Monte une carte jusqu'à ++.", "Erhöht eine Karte bis ++.",
          "Alza una carta fino a ++.", "Sobe uma carta até ++.", "カードを最大++まで強化。")},
      {std::string(L7("Combinar dos cartas", "Combine two cards", "Combiner deux cartes", "Zwei Karten kombinieren",
                      "Combina due carte", "Combinar duas cartas", "カードを2枚合成")),
       L7("Fusiona dos cartas de la misma categoría en una más fuerte.", "Merge two cards of the same category into a stronger one.",
          "Fusionne deux cartes de même catégorie en une plus forte.", "Verschmilzt zwei Karten gleicher Kategorie zu einer stärkeren.",
          "Unisci due carte della stessa categoria in una più forte.", "Funde duas cartas da mesma categoria numa mais forte.",
          "同カテゴリの2枚を1枚の強力なカードに。")},
      {std::string(L7("Quitar una carta", "Remove a card", "Retirer une carte", "Karte entfernen", "Rimuovi una carta",
                      "Remover uma carta", "カードを削除")),
       L7("Saca una carta de tu mazo para siempre.", "Remove a card from your deck forever.", "Retire une carte de ton deck pour toujours.",
          "Entfernt eine Karte dauerhaft aus deinem Deck.", "Togli una carta dal mazzo per sempre.",
          "Tira uma carta do baralho para sempre.", "カードをデッキから永久に削除。")},
      {pactoTxt, pactoQue},
      {std::string(L7("Salir", "Leave", "Sortir", "Verlassen", "Esci", "Sair", "出る")),
       L7("Vuelve al mapa sin hacer nada.", "Return to the map without doing anything.", "Retourne à la carte sans rien faire.",
          "Zurück zur Karte, ohne etwas zu tun.", "Torna alla mappa senza fare nulla.", "Volte ao mapa sem fazer nada.",
          "何もせずマップに戻る。")}};
  const int n = 6;
  e.desc_cursor = std::clamp(e.desc_cursor, 0, n - 1);
  const float rowH = 56;
  PanelN(dl, L.A(150, 118), L.A(1050, 118 + 44 + rowH * n), a.s);
  for (int i = 0; i < n; ++i) {
    const bool sel = i == e.desc_cursor;
    const float yy = 118 + 44 + rowH * i;
    if (sel) {
      dl->AddRectFilled(L.A(166, yy - 24), L.A(1034, yy + 24), IM_COL32(60, 110, 150, 230), 8 * a.s);
      dl->AddRect(L.A(166, yy - 24), L.A(1034, yy + 24), IM_COL32(255, 200, 24, 255), 8 * a.s, 0, 2.5f * a.s);
    }
    static const char* const kIco[] = {"cura", "mejorar", "ki", "quitar", "?"};
    if (i < 5) PonIcono(dl, L.A(204, yy), 19 * a.s, IconoDe(kIco[i]));
    TxtL(dl, L.A(240, yy), 23 * a.s, opciones[i].first, sel, 780 * a.s);
  }
  PanelN(dl, L.A(150, 590), L.A(1050, 704), a.s, IM_COL32(8, 24, 36, 220), IM_COL32(90, 160, 200, 180));
  {
    float yy = 620;
    for (const std::string& l : PartirN(opciones[e.desc_cursor].second, 21 * a.s, 840 * a.s)) {
      TxtL(dl, L.A(180, yy), 21 * a.s, l, false, 850 * a.s);
      yy += 30;
    }
  }
  S::mode::Help(dl, a, {{"A", L7("Elegir", "Choose", "Choisir", "Wählen", "Scegli", "Escolher", "選ぶ")}});
}

void DibujarSeleccion(ImDrawList* dl, const Lienzo& L, const S::Area& a) {
  EstadoN& e = g_e;
  FondoN(dl, a);
  const char* tit = e.sel_modo == 1 ? L7("Mejorar carta", "Upgrade card", "Améliorer une carte", "Karte verbessern",
                                         "Migliora carta", "Melhorar carta", "カード強化")
                   : e.sel_modo == 2 ? L7("Quitar carta", "Remove card", "Retirer une carte", "Karte entfernen", "Rimuovi carta",
                                          "Remover carta", "カード削除")
                   : e.sel_modo == 3 ? L7("Combinar: elige la primera", "Combine: pick the first", "Combiner : choisis la première",
                                          "Kombinieren: erste wählen", "Combina: scegli la prima", "Combinar: escolha a primeira",
                                          "合成：1枚目を選ぶ")
                                     : L7("Combinar: elige la segunda", "Combine: pick the second", "Combiner : choisis la seconde",
                                          "Kombinieren: zweite wählen", "Combina: scegli la seconda", "Combinar: escolha a segunda",
                                          "合成：2枚目を選ぶ");
  S::TitleText(dl, a, 600, 42, 760, tit, 0.95f);
  std::vector<int> idx = IndicesSeleccion(e);
  const int n = int(idx.size());
  const int vis = 8;
  e.sel_cursor = std::clamp(e.sel_cursor, 0, std::max(0, n - 1));
  const int pag = e.sel_cursor / vis;
  const int ini = pag * vis;
  PanelN(dl, L.A(120, 118), L.A(1080, 640), a.s);
  if (n == 0) {
    TxtC(dl, L.A(600, 360), 26 * a.s, L7("No hay cartas válidas", "No valid cards", "Aucune carte valide", "Keine gültige Karte",
                                         "Nessuna carta valida", "Nenhuma carta válida", "有効なカードなし"), false, 800 * a.s);
  }
  for (int r = 0; r < vis && ini + r < n; ++r) {
    const int i = idx[size_t(ini + r)];
    const CartaMazo& cm = e.mazo[size_t(i)];
    const CartaDef* d = CartaDe(cm.id);
    if (!d) continue;
    const bool sel = ini + r == e.sel_cursor;
    const float yy = 152 + 58 * r;
    if (sel) {
      dl->AddRectFilled(L.A(136, yy - 24), L.A(1064, yy + 24), IM_COL32(60, 110, 150, 230), 8 * a.s);
      dl->AddRect(L.A(136, yy - 24), L.A(1064, yy + 24), IM_COL32(255, 200, 24, 255), 8 * a.s, 0, 2.5f * a.s);
    }
    EmblemaN(dl, L.A(170, yy), 22 * a.s, d->maldita ? 4 : d->cat, d->efe);
    TxtL(dl, L.A(206, yy), 23 * a.s, NombreCarta(*d, cm.niv), sel, 340 * a.s);
    TxtR(dl, L.A(1046, yy), 20 * a.s, TextoCarta(*d, cm.niv), false, 480 * a.s);
  }
  PanelN(dl, L.A(120, 655), L.A(1080, 716), a.s, IM_COL32(8, 24, 36, 220), IM_COL32(90, 160, 200, 180));
  std::string det;
  if (n > 0) {
    const CartaMazo& cm = e.mazo[size_t(idx[size_t(e.sel_cursor)])];
    if (const CartaDef* d = CartaDe(cm.id)) {
      det = NombreCarta(*d, cm.niv) + ":  " + TextoCarta(*d, cm.niv);
      if (e.sel_modo == 1 || e.sel_modo == 3) det = TextoCarta(*d, cm.niv) + "   >   " + TextoCarta(*d, cm.niv + 1);
      det += "   (" + Num(e.sel_cursor + 1) + "/" + Num(n) + ")";
    }
  }
  TxtC(dl, L.A(600, 686), 20 * a.s, det, false, 920 * a.s);
  S::mode::Help(dl, a, {{"A", L7("Confirmar", "Confirm", "Confirmer", "Bestätigen", "Conferma", "Confirmar", "決定")},
                        {"B", L7("Volver", "Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る")}});
}

// ---- overlay: mazo y reliquias ----
bool g_overlay = false;
void AbrirOverlay() {
  g_overlay = true;
}
bool OverlayActivo() { return g_overlay; }
bool DibujarOverlay(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  (void)t;
  if (!g_overlay) return false;
  Lienzo L{dl, a, 1.25f * a.s};
  static int pag = 0;
  if (p & (NA | NB | NY)) {
    pag = 0;
    g_overlay = false;
    return true;
  }
  FondoN(dl, a);
  S::TitleText(dl, a, 600, 42, 760, L7("Mazo y reliquias", "Deck & relics", "Deck et reliques", "Deck & Reliquien",
                                       "Mazzo e reliquie", "Baralho e relíquias", "デッキと遺物"), 0.95f);
  const Totales tot = CalcularTotales(g_e);
  const Mod::Reglas g = ReglasDelNodo(g_e.combates_ganados);
  const std::string res = std::string(L7("Daño ", "Damage ", "Dégâts ", "Schaden ", "Danni ", "Dano ", "与ダメージ ")) + Num(g.dano_hecho) +
                          "%  -  " + L7("Recibes ", "Take ", "Subis ", "Erleiden ", "Subisci ", "Recebe ", "被ダメージ ") + Num(g.dano_recibido) +
                          "%  -  Ki " + Num(-g.ki_drena) + "%/s  -  " + Num(std::max(g.ncaps, 0)) + "/7 " +
                          L7("cápsulas", "capsules", "capsules", "Kapseln", "capsule", "cápsulas", "カプセル") + "  -  " +
                          L7("Sellos ", "Seals ", "Sceaux ", "Siegel ", "Sigilli ", "Selos ", "印 ") + Num(tot.sellos[0]) + "/" +
                          Num(tot.sellos[1]) + "/" + Num(tot.sellos[2]) + "/" + Num(tot.sellos[3]);
  TxtC(dl, L.A(600, 84), 20 * a.s, res, false, 1130 * a.s);
  struct Fila {
    std::string id, nom, txt, efe;
    int niv = 0, n = 1, cat = 4;
  };
  std::vector<Fila> filas;   // cartas, reliquias y pactos
  for (const CartaMazo& cm : g_e.mazo) {
    const auto it = std::find_if(filas.begin(), filas.end(), [&](const Fila& f) { return f.id == cm.id && f.niv == cm.niv; });
    if (it != filas.end()) ++it->n;
    else if (const CartaDef* d = CartaDe(cm.id))
      filas.push_back({cm.id, NombreCarta(*d, cm.niv), TextoCarta(*d, cm.niv), d->efe, cm.niv, 1, d->maldita ? 4 : d->cat});
  }
  for (const std::string& id : g_e.reliquias)
    if (const ReliquiaDef* r = ReliquiaDe(id)) filas.push_back({id, S7(r->nom), S7(r->txt), r->efe});
  for (const std::string& id : g_e.pactos)
    if (const PactoDef* q = PactoDe(id))
      filas.push_back({id, std::string(L7("Pacto: ", "Pact: ", "Pacte : ", "Pakt: ", "Patto: ", "Pacto: ", "契約：")) + S7(q->nom), S7(q->txt), q->efe});
  const bool pocas = filas.size() <= 10;   // dos columnas y letra grande mientras quepa
  const int porPag = pocas ? 10 : 21, paginas = std::max(1, (int(filas.size()) + porPag - 1) / porPag);
  if (p & (NRight | NDown | 0x0200)) ++pag;
  if (p & (NLeft | NUp | 0x0100)) pag += paginas - 1;
  pag %= paginas;
  PanelN(dl, L.P(24, 92), L.P(1256, 664), a.s);
  for (int i = pag * porPag; i < std::min(int(filas.size()), (pag + 1) * porPag); ++i) {
    const Fila& f = filas[size_t(i)];
    const int k = i - pag * porPag;
    if (pocas) {
      const float x = 48 + float(k % 2) * 604, y = 150 + float(k / 2) * 112;
      EmblemaN(dl, L.P(x + 42, y), 40 * L.u, f.cat, f.efe);
      const auto ls = PartirN(f.txt, 22 * L.u, 480 * L.u);
      TxtL(dl, L.P(x + 98, y - (ls.size() > 1 ? 31 : 17)), 28 * L.u, f.nom + (f.n > 1 ? "  x" + Num(f.n) : ""), true, 480 * L.u);
      for (size_t j = 0; j < std::min<size_t>(2, ls.size()); ++j)
        TxtL(dl, L.P(x + 98, y + (ls.size() > 1 ? 3 : 18) + 27 * float(j)), 22 * L.u, ls[j], false, 485 * L.u);
      continue;
    }
    const float x = 44 + float(k % 3) * 404, y = 132 + float(k / 3) * 78;
    EmblemaN(dl, L.P(x + 28, y), 27 * L.u, f.cat, f.efe);
    const auto ls = PartirN(f.txt, 16 * L.u, 324 * L.u);
    TxtL(dl, L.P(x + 66, y - (ls.size() > 1 ? 22 : 13)), 21 * L.u, f.nom + (f.n > 1 ? "  x" + Num(f.n) : ""), true, 324 * L.u);
    for (size_t j = 0; j < std::min<size_t>(2, ls.size()); ++j)
      TxtL(dl, L.P(x + 66, y + (ls.size() > 1 ? 3 : 14) + 20 * float(j)), 16 * L.u, ls[j], false, 330 * L.u);
  }
  if (paginas > 1) TxtR(dl, L.P(1236, 646), 18 * L.u, Num(pag + 1) + "/" + Num(paginas), true, 100 * L.u);
  if (paginas > 1)
    S::mode::Help(dl, a, {{"LB", ""}, {"RB", L7("Página", "Page", "Page", "Seite", "Pagina", "Página", "ページ")},
                          {"B", L7("Volver", "Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る")}});
  else
    S::mode::Help(dl, a, {{"B", L7("Volver", "Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る")}});
  return false;
}

// ---- flujo: Eleccion ----
void SincronizarVida(EstadoN& e, int* vida, int* vida_max) {
  if (vida_max) e.vida_max = std::clamp(*vida_max, 500, kNTopeVida);
  if (vida) e.vida = std::clamp(*vida, 1, e.vida_max);
}
void TerminarPremioCarta(EstadoN& e) {
  if (e.premio >= 2 && !e.oferta_reliquias.empty()) {
    e.premio_carta_hecha = true;
    e.fase = 2;
    e.premio_cursor = 0;
  } else {
    e.premio = 0;
    e.premio_carta_hecha = false;
    e.fase = 0;
    e.mapa_cursor = 0;
  }
}
void TerminarPremioReliquia(EstadoN& e) {
  e.premio = 0;
  e.premio_carta_hecha = false;
  e.fase = 0;
  e.mapa_cursor = 0;
}

bool g_guardado_pendiente = false;

int EleccionNueva(ImDrawList* dl, const S::Area& a, uint16_t p, const Partida& partida,
                  const std::string& camino, int dif, int ganados, int* vida, int* vida_max) {
  if (!Asegurar(partida, camino, dif)) return 1;
  EstadoN& e = g_e;
  if (g_guardado_pendiente && !EscribirEstado()) return kGuardarPendiente;
  g_guardado_pendiente = false;
  if (VictoriaPendiente(e, ganados)) {
    SincronizarVida(e, vida, vida_max);
    CompletarPelea(e);
    g_guardado_pendiente = !EscribirEstado();
    return g_guardado_pendiente ? kGuardarPendiente : 2;
  }
  if (ganados != e.combates_ganados) return 1;

  Lienzo L{dl, a, 1.25f * a.s};
  bool changed = false;
  const uint16_t in = p;

  if ((e.fase == 0 || e.fase == 7) && (in & NY)) {   // el mazo, tambien fuera de la pelea
    AbrirOverlay();
    return 1;
  }
  switch (e.fase) {
    case 0: {   // mapa
      Camino c = CaminoDe(e.camino);
      const int total = TotalColumnas(c);
      const Plan pl = HacerPlanActo(c, SemM(e), e.acto);
      if (e.piso >= pl.nCols) {
        DibujarMapa(dl, L, a);
        return 1;
      }
      std::vector<int> reach = Alcanzables(pl, e);
      if (reach.empty()) reach = {0};
      int pos = int(std::find(reach.begin(), reach.end(), e.mapa_cursor) - reach.begin());
      if (pos >= int(reach.size())) pos = 0;
      e.mapa_cursor = reach[size_t(pos)];
      if (in & (NUp | NLeft)) pos = (pos + int(reach.size()) - 1) % int(reach.size());
      if (in & (NDown | NRight)) pos = (pos + 1) % int(reach.size());
      e.mapa_cursor = reach[size_t(pos)];
      if (in & NA) {
        const int lc = e.piso;
        const int slot = e.mapa_cursor;
        const int colG = e.acto * LargoActo(c) + lc;
        if (lc < int(e.ruta.size())) e.ruta[size_t(lc)] = slot;
        const int f = e.combates_ganados;
        const Nodo nd = NodoDe(pl, c, e, SemM(e), lc, slot, f, total);
        if (nd.tipo <= 2) {
          e.pelea_col.push_back(colG);
          e.pelea_slot.push_back(slot);
          if (colG == total - 1) Mod::AjustarTotal(f + 1);
          e.fase = 7;
          REXLOG_INFO("dbz3 rogue: rework: mapa: acto {} piso {}: elige {} (slot {}, rival {}, vida {}, jefe {})", e.acto + 1, lc + 1,
                      TipoNombre(nd.tipo), slot, nd.rival, nd.vida, nd.jefeIdx >= 0 ? g_jefes[size_t(nd.jefeIdx)].id.c_str() : "-");
        } else if (nd.tipo == 3) {
          e.ultimo_tipo = 3;
          e.piso = lc + 1;
          std::vector<int> cand;
          for (size_t k = 0; k < g_eventos.size(); ++k) {
            const bool visto = std::find(e.vistos.begin(), e.vistos.end(), g_eventos[k].id) != e.vistos.end();
            if (!visto) cand.push_back(int(k));
          }
          if (cand.empty())
            for (size_t k = 0; k < g_eventos.size(); ++k) cand.push_back(int(k));
          if (!cand.empty()) {
            const int k = cand[HashN(SemM(e), 1300u + uint32_t(colG) * 3u + uint32_t(slot)) % cand.size()];
            e.evento = k;
            e.evento_cursor = 0;
            e.evento_res = -1;
            if (std::find(e.vistos.begin(), e.vistos.end(), g_eventos[size_t(k)].id) == e.vistos.end())
              e.vistos.push_back(g_eventos[size_t(k)].id);
            e.fase = 3;
            REXLOG_INFO("dbz3 rogue: rework: mapa: acto {} piso {}: evento {} (pj {})", e.acto + 1, lc + 1, g_eventos[size_t(k)].id,
                        g_eventos[size_t(k)].pj);
          }
        } else if (nd.tipo == 4) {
          e.ultimo_tipo = 4;
          e.piso = lc + 1;
          AbrirTienda(e);
        } else {
          e.ultimo_tipo = 5;
          e.piso = lc + 1;
          e.fase = 5;
          e.desc_cursor = 0;
          const std::string pid = PactoAleatorio(e, 5000 + colG * 7 + slot);
          e.pacto_ofrecido = -1;
          if (!pid.empty()) {
            for (size_t k = 0; k < g_pactos.size(); ++k)
              if (g_pactos[k].id == pid) e.pacto_ofrecido = int(k);
          }
          REXLOG_INFO("dbz3 rogue: rework: mapa: acto {} piso {}: descanso", e.acto + 1, lc + 1);
        }
        changed = true;
      }
      if (!changed) DibujarMapa(dl, L, a);
      break;
    }
    case 1: {
      const int n = int(e.oferta_cartas.size());
      if (n == 0) {
        TerminarPremioCarta(e);
        changed = true;
        break;
      }
      e.premio_cursor = std::clamp(e.premio_cursor, 0, n - 1);
      if (in & NLeft) e.premio_cursor = (e.premio_cursor + n - 1) % n;
      if (in & NRight) e.premio_cursor = (e.premio_cursor + 1) % n;
      if ((in & NX) && e.premio_rerolls > 0) {
        --e.premio_rerolls;
        ++e.premio_usados;
        const int rarezaMin = e.premio >= 2 ? 2 : 0;
        std::vector<std::string> o = OfertaCartas(e, 9000 + e.combates_ganados * 131 + e.premio_usados * 17 + 3, 3, rarezaMin);
        if (o.empty() || (rarezaMin > 0 && o.size() < 2)) o = OfertaCartas(e, 9000 + e.combates_ganados * 131 + e.premio_usados * 17 + 3, 3, 0);
        if (!o.empty()) e.oferta_cartas = o;
        e.premio_cursor = std::clamp(1, 0, std::max(0, int(e.oferta_cartas.size()) - 1));
        changed = true;
        REXLOG_INFO("dbz3 rogue: rework: premio: cambio de cartas (quedan {})", e.premio_rerolls);
      } else if (in & NY) {
        if (vida) *vida = std::min(e.vida_max, *vida + e.vida_max * (10 + SaltoExtra()) / 100);
        REXLOG_INFO("dbz3 rogue: rework: premio: saltar carta (+{}% vida)", 10 + SaltoExtra());
        TerminarPremioCarta(e);
        changed = true;
      } else if (in & NA) {
        const CartaDef* d = CartaDe(e.oferta_cartas[size_t(e.premio_cursor)]);
        if (d) {
          DarCarta(e, d->id, vida, vida_max);
          REXLOG_INFO("dbz3 rogue: rework: premio: carta {} (mazo {})", d->id, e.mazo.size());
        }
        TerminarPremioCarta(e);
        changed = true;
      }
      if (!changed) DibujarPremioCarta(dl, L, a);
      break;
    }
    case 2: {
      const int n = int(e.oferta_reliquias.size());
      if (n == 0) {
        TerminarPremioReliquia(e);
        changed = true;
        break;
      }
      e.premio_cursor = std::clamp(e.premio_cursor, 0, n - 1);
      if (in & NLeft) e.premio_cursor = (e.premio_cursor + n - 1) % n;
      if (in & NRight) e.premio_cursor = (e.premio_cursor + 1) % n;
      if (in & NY) {
        e.zeni += 60;
        REXLOG_INFO("dbz3 rogue: rework: premio: saltar reliquia (+60 Zenie)");
        TerminarPremioReliquia(e);
        changed = true;
      } else if (in & NA) {
        DarReliquia(e, e.oferta_reliquias[size_t(e.premio_cursor)], vida, vida_max);
        TerminarPremioReliquia(e);
        changed = true;
      }
      if (!changed) DibujarPremioReliquia(dl, L, a);
      break;
    }
    case 3: {
      if (e.evento < 0 || e.evento >= int(g_eventos.size()) || e.evento_res >= int(g_eventos[size_t(e.evento)].ops.size())) {
        e.fase = 0;
        changed = true;
        break;
      }
      const EventoDef& ev = g_eventos[size_t(e.evento)];
      const int no = int(ev.ops.size());
      if (e.evento_res < 0) {
        e.evento_cursor = std::clamp(e.evento_cursor, 0, std::max(0, no - 1));
        if (in & NUp) e.evento_cursor = (e.evento_cursor + no - 1) % std::max(1, no);
        if (in & NDown) e.evento_cursor = (e.evento_cursor + 1) % std::max(1, no);
        if ((in & NA) && no > 0) {
          e.evento_res = e.evento_cursor;
          AplicarOpcionEvento(e, ev.ops[size_t(e.evento_cursor)], vida, vida_max);
          const std::string& efe = ev.ops[size_t(e.evento_cursor)].efe;
          REXLOG_INFO("dbz3 rogue: rework: evento {}: opcion {} ({} {})", ev.id, e.evento_res, efe, ev.ops[size_t(e.evento_cursor)].val);
          if (efe == "mejorar" || efe == "quitar") {
            AbrirSeleccion(e, efe == "mejorar" ? 1 : 2, 0);
            e.evento = e.evento_res = -1;
          }
          changed = true;
        }
      } else if (in & NA) {
        e.fase = 0;
        e.evento = -1;
        e.evento_res = -1;
        e.mapa_cursor = 0;
        changed = true;
      }
      if (!changed) DibujarEvento(dl, L, a);
      break;
    }
    case 4: {
      const int nCart = int(e.tienda_cartas.size());
      const int n = nCart + 2;
      e.tienda_cursor = std::clamp(e.tienda_cursor, 0, n - 1);
      if (in & (NUp | NLeft)) e.tienda_cursor = (e.tienda_cursor + n - 1) % n;
      if (in & (NDown | NRight)) e.tienda_cursor = (e.tienda_cursor + 1) % n;
      if (in & NB) {
        e.fase = 0;
        e.mapa_cursor = 0;
        changed = true;
      } else if (in & NA) {
        if (e.tienda_cursor < nCart) {
          const int pr = e.tienda_precios[size_t(e.tienda_cursor)];
          if (!e.tienda_vendida[size_t(e.tienda_cursor)] && e.zeni >= pr) {
            e.zeni -= pr;
            e.tienda_vendida[size_t(e.tienda_cursor)] = 1;
            DarCarta(e, e.tienda_cartas[size_t(e.tienda_cursor)], vida, vida_max);
            REXLOG_INFO("dbz3 rogue: rework: tienda: compra carta {} por {} (quedan {} Zenie)", e.tienda_cartas[size_t(e.tienda_cursor)], pr, e.zeni);
            changed = true;
          }
        } else if (e.tienda_cursor == nCart) {
          if (!e.tienda_rel.empty() && !e.tienda_rel_vendida && e.zeni >= e.tienda_rel_precio) {
            e.zeni -= e.tienda_rel_precio;
            e.tienda_rel_vendida = true;
            DarReliquia(e, e.tienda_rel, vida, vida_max);
            REXLOG_INFO("dbz3 rogue: rework: tienda: compra reliquia {} por {}", e.tienda_rel, e.tienda_rel_precio);
            changed = true;
          }
        } else {
          if (!e.tienda_quitar_usado && e.zeni >= e.tienda_borrar_precio && e.mazo.size() > 1) {
            AbrirSeleccion(e, 2, 4);
            changed = true;
          }
        }
      }
      if (!changed) DibujarTienda(dl, L, a);
      break;
    }
    case 5: {
      const int n = 6;
      e.desc_cursor = std::clamp(e.desc_cursor, 0, n - 1);
      if (in & NUp) e.desc_cursor = (e.desc_cursor + n - 1) % n;
      if (in & NDown) e.desc_cursor = (e.desc_cursor + 1) % n;
      if (in & NA) {
        const Totales tot = CalcularTotales(e);
        if (e.desc_cursor == 0) {
          const int pct = 30 + std::max(0, tot.descanso);
          if (vida) *vida = std::min(e.vida_max, *vida + e.vida_max * pct / 100);
          REXLOG_INFO("dbz3 rogue: rework: descanso: curar {}%", pct);
          e.fase = 0;
          e.mapa_cursor = 0;
          changed = true;
        } else if (e.desc_cursor == 1) {
          AbrirSeleccion(e, 1, 5);
          changed = true;
        } else if (e.desc_cursor == 2) {
          AbrirSeleccion(e, 3, 5);
          changed = true;
        } else if (e.desc_cursor == 3) {
          if (e.mazo.size() > 1) {
            AbrirSeleccion(e, 2, 5);
            changed = true;
          }
        } else if (e.desc_cursor == 4) {
          if (e.pacto_ofrecido >= 0 && e.pacto_ofrecido < int(g_pactos.size())) {
            const std::string id = g_pactos[size_t(e.pacto_ofrecido)].id;
            DarPacto(e, id, vida, vida_max);
            e.pacto_ofrecido = -1;
            e.fase = 0;
            e.mapa_cursor = 0;
            changed = true;
          }
        } else {
          e.fase = 0;
          e.mapa_cursor = 0;
          changed = true;
        }
      }
      if (!changed) DibujarDescanso(dl, L, a);
      break;
    }
    case 6: {
      std::vector<int> idx = IndicesSeleccion(e);
      const int n = int(idx.size());
      if (n == 0) {
        if (in & (NA | NB)) {
          e.fase = e.sel_volver;
          changed = true;
        } else {
          DibujarSeleccion(dl, L, a);
        }
        break;
      }
      e.sel_cursor = std::clamp(e.sel_cursor, 0, n - 1);
      if (in & NUp) e.sel_cursor = (e.sel_cursor + n - 1) % n;
      if (in & NDown) e.sel_cursor = (e.sel_cursor + 1) % n;
      if (in & NB) {
        e.fase = e.sel_volver;
        changed = true;
      } else if (in & NA) {
        const int i = idx[size_t(e.sel_cursor)];
        if (e.sel_modo == 1) {
          const std::string id = e.mazo[size_t(i)].id;
          e.mazo[size_t(i)].niv = std::min(2, e.mazo[size_t(i)].niv + 1);
          REXLOG_INFO("dbz3 rogue: rework: carta mejorada {} (nivel {})", id, e.mazo[size_t(i)].niv);
          e.fase = 0;
          e.mapa_cursor = 0;
          changed = true;
        } else if (e.sel_modo == 2) {
          const std::string id = e.mazo[size_t(i)].id;
          e.mazo.erase(e.mazo.begin() + i);
          REXLOG_INFO("dbz3 rogue: rework: carta quitada {} (mazo {})", id, e.mazo.size());
          if (e.sel_volver == 4) {
            e.tienda_quitar_usado = true;
            e.zeni -= e.tienda_borrar_precio;
            e.fase = 4;
          } else {
            e.fase = 0;
            e.mapa_cursor = 0;
          }
          changed = true;
        } else if (e.sel_modo == 3) {
          e.sel_a = i;
          e.sel_modo = 4;
          e.sel_cursor = 0;
          changed = true;
        } else if (e.sel_modo == 4) {
          const std::string ida = e.mazo[size_t(e.sel_a)].id;
          const std::string idb = e.mazo[size_t(i)].id;
          e.mazo[size_t(e.sel_a)].niv = std::min(2, e.mazo[size_t(e.sel_a)].niv + 1);
          const int niv = e.mazo[size_t(e.sel_a)].niv;
          e.mazo.erase(e.mazo.begin() + i);
          REXLOG_INFO("dbz3 rogue: rework: cartas combinadas {} + {} -> {} (nivel {}, mazo {})", ida, idb, ida, niv, e.mazo.size());
          e.fase = 0;
          e.mapa_cursor = 0;
          changed = true;
        }
      }
      if (!changed) DibujarSeleccion(dl, L, a);
      break;
    }
    case 7: {
      if (in & NB) return 1;
      if (in & NA) {
        Camino c = CaminoDe(e.camino);
        const int total = TotalColumnas(c);
        const int f = e.combates_ganados;
        if (f < int(e.pelea_col.size()) && f < int(e.pelea_slot.size())) {
          const int colG = e.pelea_col[size_t(f)];
          const Plan pl = HacerPlanActo(c, SemM(e), colG / LargoActo(c));
          if (colG == total - 1) Mod::AjustarTotal(f + 1);
          Mod::SetSiguiente(PeleaDe(NodoDe(pl, c, e, SemM(e), colG % LargoActo(c), e.pelea_slot[size_t(f)], f, total), CalcularTotales(e)));
        }
        return 0;
      }
      DibujarBrief(dl, L, a);
      break;
    }
    default:
      e.fase = 0;
      break;
  }

  if (changed) {
    SincronizarVida(e, vida, vida_max);
    g_guardado_pendiente = !EscribirEstado();
    return g_guardado_pendiente ? kGuardarPendiente : 2;
  }
  return 1;
}

// ---- selector de caminos (rogue_caminos.cpp): lo que cambia con el mapa ----
// Sin contar actos ni jefes: eso lo ensena ResumenCamino con los datos (y cambia con DBZ3_TEST_ROGUE). '#' = lo que curas al ganar.
std::string TextoCamino(const std::string& id) {
  const Camino c = CaminoDe(id);
  std::string s;
  if (id == "torre")
    s = L7("Un jefe al final de cada acto. Tú eliges el camino en el mapa. La vida se llena en cada pelea.",
           "A boss at the end of each act. You choose your path on the map. Health refills every fight.",
           "Un boss à la fin de chaque acte. Tu choisis ton chemin sur la carte. La vie se remplit à chaque combat.",
           "Am Ende jedes Akts ein Boss. Du wählst deinen Weg auf der Karte. Das Leben füllt sich vor jedem Kampf.",
           "Un boss alla fine di ogni atto. Scegli tu la strada sulla mappa. La vita si riempie a ogni scontro.",
           "Um chefe no fim de cada ato. Você escolhe o caminho no mapa. A vida enche em cada combate.",
           "各幕の最後にボス。マップで道を選ぶ。戦闘ごとにHP全回復。");
  else if (id == "abismo")
    s = L7("Cada piso es más duro y sigues con la vida que te quede (+# al ganar). Desde el sexto combate hay una regla extra.",
           "Each floor is harder and you keep the health you have left (+# per win). From the sixth fight on there is an extra rule.",
           "Chaque étage est plus dur et tu gardes la vie qu'il te reste (+# par victoire). Dès le sixième combat, une règle en plus.",
           "Jede Etage ist härter und dein Restleben bleibt (+# pro Sieg). Ab dem sechsten Kampf gilt eine Zusatzregel.",
           "Ogni piano è più duro e tieni la vita che ti resta (+# a vittoria). Dal sesto scontro c'è una regola in più.",
           "Cada andar é mais difícil e você fica com a vida que restar (+# por vitória). A partir do sexto combate há uma regra extra.",
           "進むほど厳しい。HPは引き継ぎ（勝利で+#）。6戦目からは新ルールも。");
  else if (id == "supervivencia")
    s = L7("La vida no se rellena (+# al ganar). Unas peleas van contrarreloj y en otras el rival se regenera.",
           "Health does not refill (+# per win). Some fights are timed and in others the rival regenerates.",
           "La vie ne se remplit pas (+# par victoire). Certains combats sont chronométrés, dans d'autres le rival se régénère.",
           "Das Leben füllt sich nicht auf (+# pro Sieg). Manche Kämpfe gehen auf Zeit, in anderen regeneriert der Gegner.",
           "La vita non si riempie (+# a vittoria). Alcuni scontri sono a tempo, in altri il rivale si rigenera.",
           "A vida não enche (+# por vitória). Alguns combates são contra o tempo. Em outros, o rival se regenera.",
           "HP全回復なし（勝利で+#）。時間制限や敵が回復する戦いも。");
  else if (id == "kumite")
    s = L7("Jefe tras jefe, cada uno con su regla, y una parada para prepararte antes de cada uno. Recuperas # de vida por jefe.",
           "Boss after boss, each with its own rule, and a stop to prepare before each one. Recover # health per boss.",
           "Boss après boss, chacun avec sa règle, et une halte pour te préparer avant chacun. Tu récupères # de vie par boss.",
           "Boss auf Boss mit je eigener Regel und eine Rast zur Vorbereitung vor jedem. # Leben pro Boss zurück.",
           "Un boss dopo l'altro, ognuno con la sua regola, e una sosta per prepararti prima di ognuno. Recuperi # vita per boss.",
           "Chefe atrás de chefe, cada um com sua regra, e uma parada para se preparar antes de cada um. +# de vida por chefe.",
           "固有ルールを持つボスとの連戦。各戦の前に準備の休憩。ボスごとにHP+#。");
  else if (id == "kumite2")
    s = L7("Los jefes vienen en orden fijo, sin poder elegir, y llegas con menos cartas. Recuperas # de vida por jefe.",
           "Bosses come in a fixed order, with no choice, and you arrive with fewer cards. Recover # health per boss.",
           "Les boss arrivent dans un ordre fixe, sans choix, et tu as moins de cartes. Tu récupères # de vie par boss.",
           "Die Bosse kommen in fester Reihenfolge, ohne Auswahl, und du hast weniger Karten. # Leben pro Boss zurück.",
           "I boss arrivano in ordine fisso, senza scelta, e hai meno carte. Recuperi # vita per boss.",
           "Os chefes vêm em ordem fixa, sem escolha, e você chega com menos cartas. +# de vida por chefe.",
           "ボスの順番は固定で選択不可、カードも少ない。ボスごとにHP+#。");
  else if (id == "semana")
    s = L7("La regla de la semana manda en todos los combates, también contra los jefes. Cambia cada lunes.",
           "The rule of the week applies in every fight, bosses included. It changes every Monday.",
           "La règle de la semaine s'applique à chaque combat, boss compris. Elle change chaque lundi.",
           "Die Regel der Woche gilt in jedem Kampf, auch gegen Bosse. Sie wechselt jeden Montag.",
           "La regola della settimana vale in ogni scontro, boss compresi. Cambia ogni lunedì.",
           "A regra da semana vale em todos os combates, chefes incluídos. Muda toda segunda-feira.",
           "全戦闘に今週のルール、ボス戦も対象。毎週月曜に更新。");
  else if (id == "simulacion")
    s = L7("Ganar no cura: planea bien dónde descansar, qué mejorar y qué dejar.",
           "Winning does not heal: plan where to rest, what to upgrade and what to skip.",
           "Gagner ne soigne pas : prévois où te reposer, quoi améliorer et quoi laisser.",
           "Siege heilen nicht: Plane, wo du rastest, was du verbesserst und was du auslässt.",
           "Vincere non cura: pianifica dove riposare, cosa migliorare e cosa lasciare.",
           "Vencer não cura: planeje onde descansar, o que melhorar e o que deixar.",
           "勝っても回復なし。休憩と強化を計画しよう。");
  else if (id == "torneo")
    s = L7("Rivales elegidos por su fuerza en el Ranking, hasta la final, con una parada antes de cada eliminatoria.",
           "Rivals picked by their Ranking strength, up to the final, with a stop before each round.",
           "Des rivaux choisis selon leur force au Classement, jusqu'à la finale, avec une halte avant chaque tour.",
           "Gegner nach Ranglistenstärke bis zum Finale, mit einer Rast vor jeder Runde.",
           "Rivali scelti per la forza nel Ranking, fino alla finale, con una sosta prima di ogni turno.",
           "Rivais escolhidos pela força no Ranking, até a final, com uma parada antes de cada eliminatória.",
           "ランキングの強さで選ばれた相手と決勝まで戦う。各戦の前に休憩。");
  if (const size_t m = s.find('#'); m != std::string::npos) s.replace(m, 1, Num(c.rivales == "jefes" ? c.cura_jefe : c.cura));
  return s;
}
std::string ResumenCamino(const Camino& c) {
  std::string s = NumActos(c) == 1 ? std::string(L7("1 acto", "1 act", "1 acte", "1 Akt", "1 atto", "1 ato", "1幕")) : Num(NumActos(c)) + L7(" actos", " acts", " actes", " Akte", " atti", " atos", "幕");
  s += "  -  " + Num(TotalColumnas(c)) + L7(" pisos", " floors", " étages", " Etagen", " piani", " andares", "階") + "  -  ";
  return s + (c.vida == "llena" ? L7("vida llena", "full health", "vie pleine", "volles Leben", "vita piena", "vida cheia", "HP全回復")
                                : L7("la vida se arrastra", "health carries over", "la vie se reporte", "Leben bleibt", "la vita si trascina",
                                     "a vida mantém-se", "HP引き継ぎ"));
}

// ---- HUD, fin y overlay ----
std::string TextoHudNuevo(int ganados) {
  if (!g_e.activo) return {};
  Camino c = CaminoDe(g_e.camino);
  const int total = TotalColumnas(c);
  std::string s = std::string(L7("Acto ", "Act ", "Acte ", "Akt ", "Atto ", "Ato ", "幕 ")) + Num(g_e.acto + 1) + "/" +
                  Num(NumActos(c)) + "  -  " + L7("Piso ", "Floor ", "Étage ", "Etage ", "Piano ", "Andar ", "階層 ") +
                  Num(std::min(g_e.piso + 1, LargoActo(c)));
  const int f = std::clamp(ganados, 0, std::max(0, int(g_e.pelea_col.size()) - 1));
  if (f < int(g_e.pelea_col.size()) && f < int(g_e.pelea_slot.size())) {
    const int colG = g_e.pelea_col[size_t(f)];
    const Plan p = HacerPlanActo(c, SemM(g_e), colG / LargoActo(c));
    const int local = colG % LargoActo(c);
    if (local < p.nCols) s += std::string("  -  ") + TipoNombre(NodoDe(p, c, g_e, SemM(g_e), local, g_e.pelea_slot[size_t(f)], f, total).tipo);
  }
  return s;
}

bool DatosFinNuevos(DatosFin* d, const Partida& partida, const std::string& camino, int dif, int ganados) {
  if (!Asegurar(partida, camino, dif)) return false;
  Camino c = CaminoDe(g_e.camino);
  const int total = TotalColumnas(c);
  int jefes = 0;
  for (int f = 0; f < std::min(ganados, int(g_e.pelea_col.size())); ++f) {
    const int colG = g_e.pelea_col[size_t(f)];
    const int slot = f < int(g_e.pelea_slot.size()) ? g_e.pelea_slot[size_t(f)] : 0;
    const Plan p = HacerPlanActo(c, SemM(g_e), colG / LargoActo(c));
    const int local = colG % LargoActo(c);
    if (local < p.nCols) {
      const Nodo n = NodoDe(p, c, g_e, SemM(g_e), local, slot, f, total);
      if (n.tipo == 2 && n.jefeIdx >= 0) ++jefes;
    }
  }
  const Totales t = CalcularTotales(g_e);
  d->rework = true;
  d->jugador = partida.jugador;
  d->ganados = ganados;
  d->semilla = g_e.semilla;
  d->camino = g_e.camino;
  d->dif = g_e.dif;
  d->jefes = jefes;
  d->completo = ganados > 0 && !g_e.pelea_col.empty() && int(g_e.pelea_col.size()) >= ganados &&
                g_e.pelea_col[size_t(ganados - 1)] == total - 1;
  d->vida = d->completo ? g_e.vida : 0;
  for (int k = 0; k < 4; ++k) d->sellos[k] = t.sellos[k];
  return true;
}
void AlCerrarPartidaNueva(const Partida& partida, const std::string& camino, int dif) {
  if (!Asegurar(partida, camino, dif)) return;
  REXLOG_INFO("dbz3 rogue: rework: fin de partida (camino {}, acto {}, piso {}, peleas {}, zeni {})", g_e.camino, g_e.acto + 1,
              g_e.piso, g_e.combates_ganados, g_e.zeni);
  g_e.activo = false;
  EscribirEstado();
}

}  // namespace nuevo
