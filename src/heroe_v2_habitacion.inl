// dbz3 - Modo Heroe, Habitacion (maqueta_2_habitacion de E:\DBZ3HD_trabajo\heroe_rediseno; ajuste dbz3_heroe_habitacion, ENCENDIDO
// de serie). La casa del heroe (ref. 23 de UT): carta del heroe a la izquierda, lista de 5 entradas a la derecha (Aspecto,
// Evolucion, Maestros, Tecnicas, Ficha) con su valor, una linea de descripcion, radar con las Esferas.
// Solo dibuja y mueve su cursor: lo que hace cada entrada lo decide rpg.cpp (abre Crear, Evolucion, Maestros, Movesets o la ficha
// y vuelve aqui). Cambiar el traje o el maestro con izquierda/derecha se hace aqui y avisa con Hab::kCambio (rpg.cpp guarda).
// Se incluye en heroe_ui.cpp junto a los otros heroe_v2_*.inl (usa FiguraV2, ControlesVistaV2, RadarV2, PlacaDuV2).
// Medidas en px del lienzo 1600x900 (= maqueta 1920x1080 x 0,8333).
namespace {

int g_hab_cur = 0;                // fila elegida
int g_hab_nuevos = 0;             // se actualiza al entrar o volver de Colección, no en cada cuadro
constexpr int kHabFilas = 6;      // Aspecto, Evolucion, Maestros, Tecnicas, Ficha y (con dbz3_heroe_recompensas) Coleccion
int NumFilasHab() { return H::RecompensasActivas() ? kHabFilas : kHabFilas - 1; }   // HEROE-REC: la 6.a fila solo con el ajuste
std::string g_hab_aviso;
int g_hab_receta = -1;

// Tabla propia de siete idiomas: no depende de anadir claves al launcher.
const char* TextoCasaHabitacion(bool nombre) {
  struct Texto { const char *idioma, *casa, *capsule, *kame; };
  static const Texto textos[] = {
      {"es", "Casa", "Capsule Corp.", "Kame House"},
      {"en", "Home", "Capsule Corp.", "Kame House"},
      {"it", "Casa", "Capsule Corp.", "Casa di Kame"},
      {"de", "Zuhause", "Capsule Corp.", "Kame-Haus"},
      {"fr", "Maison", "Capsule Corp.", "Kame House"},
      {"pt", "Casa", "Corporação Cápsula", "Casa do Kame"},
      {"ja", "住まい", "カプセルコーポレーション", "カメハウス"},
  };
  const Texto* texto = &textos[1];
  for (const Texto& t : textos)
    if (!std::strcmp(T::LangCode(), t.idioma)) { texto = &t; break; }
  return !nombre ? texto->casa : H::CasaActual() == H::CasaHabitacion::kKame ? texto->kame : texto->capsule;
}

constexpr int kLugarCapsule = 3;   // Zona urbana: la Capsule Corp. esta en la ciudad (escenarios.cpp)

bool PulsarCasaHabitacion(const S::Area& a) {
  const S::Area q = v2::Lienzo(a);
  return ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(q.At(583, 128), q.At(1533, 186));
}

// Formas de la raza del heroe: (abiertas + base, total + base) y el nombre de la ultima abierta (la "actual").
struct ResumenEvo {
  int abiertas = 1, total = 1;
  std::string actual;
};
ResumenEvo ResumenEvolucion() {
  ResumenEvo r;
  r.actual = T::T("Forma base", "Base form");
  const std::vector<H::InfoForma> v = H::FormasDeRaza(H::RazaEvolucion());
  r.total += int(v.size());
  for (const H::InfoForma& f : v)
    if (f.estado == 0) ++r.abiertas, r.actual = f.nombre;
  return r;
}

std::string ValorHabitacion(int fila) {
  switch (fila) {
    case 0:
      if (g_hab_receta >= 0) return RecetaEtiqueta(g_hab_receta);
      return H::NombreCuerpo() + ", " + T::T("Traje ", "Costume ") + H::TrajeDeN();
    case 1: {
      if (!H::EvolucionActiva()) return T::T("Apagado", "Off");
      const ResumenEvo r = ResumenEvolucion();
      return r.actual + ", " + Num(r.abiertas) + "/" + Num(r.total);
    }
    case 2: {
      const int m = H::MaestroActual();
      return m >= 0 ? M::Nombre(H::Maestro(m).id) + " " + Num(H::Maestro(m).entreno) + " %" : std::string(T::T("Sin maestro", "No master"));
    }
    case 3: {
      const int huecos = H::TecnicasV2On() ? 4 : 3;   // HEROE-TEC: el 4.o es la esquiva
      int n = 0;
      for (int k = 0; k < huecos; ++k) n += H::Equipada(k) != 0;
      return Num(n) + "/" + Num(huecos) + " " + T::T("huecos", "slots");
    }
    case 5: {
      std::string valor = Num(H::ColeccionPorcentaje()) + " %";
      if (g_hab_nuevos > 0 && REXCVAR_GET(dbz3_heroe_premios_visibles))
        valor += "  ·  " + Num(g_hab_nuevos) + (g_hab_nuevos == 1 ? T::T(" nuevo", " new") : T::T(" nuevos", " new"));
      return valor;
    }
    default: {
      std::string r;   // camino recorrido: las marcas de ruta con nombre ("Nave y Laboratorio")
      for (const std::string& m : H::MarcasRuta()) {
        const char* n = m == "camino_nave" ? T::T("Nave", "Ship") : m == "camino_vegeta" ? "Vegeta" : m == "camino_lab" ? T::T("Laboratorio", "Lab")
                        : m == "camino_ciudad" ? T::T("Ciudad", "City") : nullptr;
        if (n) r += (r.empty() ? "" : T::T(" y ", " and ")) + std::string(n);
      }
      if (H::ColeccionVueltasOn()) {
        const int nf = int(H::FinalesCompletados().size());
        if (H::RutaCompletada())
          return std::string(T::T("Finales ", "Endings ")) + Num(nf) + "/3 · " + T::T("Nueva vuelta", "New lap");
        if (!r.empty() && (H::VueltaRuta() > 1 || nf > 0))
          return std::string(T::T("Vuelta ", "Lap ")) + Num(H::VueltaRuta()) + " · " + r + " · " + Num(nf) + "/3";
        if (!r.empty()) return r;
        if (H::VueltaRuta() > 1 || nf > 0)
          return std::string(T::T("Vuelta ", "Lap ")) + Num(H::VueltaRuta()) + " · " + T::T("Finales ", "Endings ") + Num(nf) + "/3";
      }
      if (!r.empty()) return r;
      const int s = H::Saga();
      return s >= 0 && s < H::kSagasJugables ? std::string(H::NombreSaga(s)) : std::string(T::T("Completada", "Completed"));
    }
  }
}

std::string DescripcionHabitacion(int fila) {
  switch (fila) {
    case 0: return T::T("Cambia pelo, traje, colores y logo. La raza no cambia.", "Change hair, costume, colors and logo. Your race stays.");
    case 1: return T::T("Las formas de tu raza y lo que abre cada camino.", "The forms of your race and what each path unlocks.");
    case 2: return T::T("Elige maestro: cada uno da su estilo y sus técnicas.", "Choose a master: each gives a style and techniques.");
    case 3:
      if (REXCVAR_GET(dbz3_heroe_ayuda_esquiva) && H::TecnicasV2On())
        return T::T("Equipa tus 4 técnicas: definitiva, dos de ki y esquiva.", "Equip your 4 techniques: ultimate, two ki moves and dodge.");
      return T::T("Equipa tus 3 técnicas: definitiva y dos de ki.", "Equip your 3 techniques: ultimate and two ki moves.");
    case 5: return T::T("Técnicas, títulos y formas que has ganado, y lo que falta.", "Techniques, titles and forms you have earned, and what is missing.");
    default: return T::T("Tu nivel, tus barras y el camino recorrido.", "Your level, bars and the path so far.");
  }
}

// Caja fina de una fila / cabecera: interior oscuro del panel y el marco naranja del juego a escala pequena (las filas de la
// maqueta llevan el mismo marco 2033_05 en fino); el marco sobresale ~7 px, por eso el hueco entre filas.
void CajaFinaHab(ImDrawList* dl, const S::Area& q, float x0, float y0, float x1, float y1) {
  S::Frame(dl, q.At(x0 + 6, y0 + 6), q.At(x1 - 6, y1 - 6), q.s * 0.42f);
}

void DibujarHabitacionV2(ImDrawList* dl, const S::Area& a, float t, uint16_t p, double ahora) {
  const bool kame = H::CasaActual() == H::CasaHabitacion::kKame;   // los dos fondos son del propio juego
  // La sala 3D es una ciudad: vale para Capsule Corp. Kame House tiene su propio dibujo en el juego.
  const bool escena = !kame && dbz3::heroe_creador_3d::SalaVisible();
  const S::Area q = v2::Lienzo(a);
  constexpr float cx0 = 67, cy0 = 142, cx1 = 533, cy1 = 717;   // carta del héroe
  const MotorAqui aqui(!escena);
  const bool motor = !escena && MotorListo(), ciudad = escena || (motor && !kame);   // la ciudad se ve a pantalla completa
  auto fondo = [&] {
    if (ciudad) {
      const S::Imagen g = S::GuestImage(ImGui::GetIO());
      dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 8, 28, 40));
    } else if ((kame || !FondoPanoramica(dl, a, kLugarCapsule)) && !v2::Fondo(dl, a, v2::kFondoFicha)) {
      FondoSinAnfitrion(dl, a);
    }
    {   // -25 % en el tercio de abajo (degradado negro desde y 680 de 1080)
      const S::Imagen g = S::GuestImage(ImGui::GetIO());
      const float y0 = g.p0.y + (g.p1.y - g.p0.y) * 680.0f / 1080.0f;
      dl->AddRectFilledMultiColor(ImVec2(g.p0.x, y0), g.p1, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 64),
                                  IM_COL32(0, 0, 0, 64));
    }
  };
  if (motor && kame) {   // la casa, alrededor de la carta: dentro se ve la escena del motor
    const S::Imagen g = S::GuestImage(ImGui::GetIO());
    const ImVec2 c0 = q.At(cx0, cy0), c1 = q.At(cx1, cy1);
    for (const ImVec4& r : {ImVec4(g.p0.x, g.p0.y, g.p1.x, c0.y), ImVec4(g.p0.x, c1.y, g.p1.x, g.p1.y),
                            ImVec4(g.p0.x, c0.y, c0.x, c1.y), ImVec4(c1.x, c0.y, g.p1.x, c1.y)}) {
      dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.z, r.w), true);
      fondo();
      dl->PopClipRect();
    }
  } else fondo();
  S::BannerBeta(dl, q, T::T("Habitación", "Room"), nullptr, 1.2f, -14.0f);   // rótulo al tamaño de la maqueta; BETA sin tocar el marco de la carta
  // carta del heroe (izquierda): marco naranja, el traje completo dentro del marco, sobre su propia peana
  S::Frame(dl, q.At(cx0, cy0), q.At(cx1, cy1), q.s, !motor);
  {
    const ImVec2 c0 = q.At(cx0 + 16, cy0 + 16), c1 = q.At(cx1 - 16, cy1 - 16);
    dl->PushClipRect(c0, c1, true);
    const S::Pic pan = escena || kame ? S::Pic{} : PiezaEsc("heroe_pan_", kLugarCapsule);
    if (const S::Pic casa = escena || motor ? S::Pic{} : pan ? pan : S::Img(v2::kFondoFicha)) {
      const float sw = pan ? pan.w : 912.0f, sh = pan ? pan.w * 9.0f / 16.0f : 684.0f;   // interior = la casa desenfocada (9 tomas desplazadas) con tinte azul, como la maqueta
      const S::Imagen g = S::GuestImage(ImGui::GetIO());
      const float gw = g.p1.x - g.p0.x, gh = g.p1.y - g.p0.y;
      const ImVec4 src(sw * (c0.x - g.p0.x) / gw, sh * (c0.y - g.p0.y) / gh, sw * (c1.x - g.p0.x) / gw, sh * (c1.y - g.p0.y) / gh);
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          S::DrawPic(dl, casa, ImVec2(c0.x + dx * 9 * q.s, c0.y + dy * 9 * q.s), ImVec2(c1.x + dx * 9 * q.s, c1.y + dy * 9 * q.s), src, IM_COL32(255, 255, 255, 80));
      dl->AddRectFilled(c0, c1, IM_COL32(18, 32, 85, 175));
    }
    const float k = 0.96f;   // margen lateral para las manos en la pose de guardia
    S::Area qf = q;
    qf.s = q.s * k;
    qf.p0 = q.At((cx0 + cx1) * 0.5f - v2::kFigCx * k, cy1 - 68.f - v2::kFigPies * k);
    qf.p1 = ImVec2(qf.p0.x + 1600.0f * qf.s, qf.p0.y + 900.0f * qf.s);
    // Sólo la figura lleva zoom. El aviso pertenece al marco visible, no al lienzo ampliado.
    std::string aviso;
    FiguraV2(dl, qf, false, false, REXCVAR_GET(dbz3_heroe_aviso_vista) ? &aviso : nullptr);
    if (!aviso.empty()) {
      constexpr float ancho = cx1 - cx0 - 2 * 16 - 2 * 18;
      if (v2::Ancho(v2::kLetraPeque * q.s, aviso) <= ancho * q.s) {
        v2::Caja(dl, q, cx0 + 16, 514, cx1 - 16, 574);
        v2::Texto(dl, q, (cx0 + cx1) * .5f, 544, v2::kLetraPeque, aviso, 1);
      } else {
        v2::Explicacion(dl, q, cx0 + 16, 482, cx1 - 16, aviso, 4);
      }
    }
    dl->PopClipRect();
  }
  // El bocadillo de Duelo deja el radar y la ayuda libres.
  const std::string ayuda = g_hab_aviso.empty() ? DescripcionHabitacion(g_hab_cur) : g_hab_aviso;
  S::Speech(dl, q.At(cx0, 735), q.At(1250, 826), q.s * .79f, ayuda.c_str(), .22f);
  // cabecera y lista (derecha)
  constexpr float lx0 = 583, lx1 = 1533;
  {
    CajaFinaHab(dl, q, lx0, 128, lx1, 186);   // la cabecera, caja fina como la maqueta
    const std::string cab = std::string(TextoCasaHabitacion(false)) + ": " + TextoCasaHabitacion(true);
    v2::Texto(dl, q, (lx0 + lx1) * 0.5f, 157, v2::kLetraTitulo, cab, 1, 2, false, false, 720);
    const float h = 38 * q.s;
    S::Glyph(dl, "LB", q.At(lx0 + 28, 157), h);
    const float rw = S::Glyph(nullptr, "RB", ImVec2(), h);
    S::Glyph(dl, "RB", ImVec2(q.At(lx1 - 28, 157).x - rw, q.At(0, 157).y), h);
  }
  static const char* kNomEs[kHabFilas] = {"Aspecto", "Evolución", "Maestros", "Técnicas", "Ficha", "Colección"};
  static const char* kNomEn[kHabFilas] = {"Appearance", "Evolution", "Masters", "Techniques", "Profile", "Collection"};
  const bool seis_filas = NumFilasHab() == kHabFilas;
  v2::Panel(dl, q, lx0, 202, lx1, 702);
  for (int i = 0; i < NumFilasHab(); ++i) {
    // Con Coleccion, repartir las seis filas por encima del radar sin cambiar su navegacion.
    const float alto = 456.f / NumFilasHab(), cy = 224 + (i + .5f) * alto;
    const bool sel = i == g_hab_cur;
    if (sel) v2::Franja(dl, q, lx0 + 22, cy - alto * .47f, lx1 - 22, cy + alto * .47f, t);
    const bool apagada = i == 1 && !H::EvolucionActiva();
    // sin iconos: la maqueta aprobada no los lleva (el arte de GPT queda en ingame_ui/heroe, sin usar)
    v2::Texto(dl, q, lx0 + 36, cy, v2::kLetraTitulo, T::T(kNomEs[i], kNomEn[i]), 0, sel ? 2 : 0, sel, apagada, 330);
    const std::string val = ValorHabitacion(i);
    v2::Texto(dl, q, 1242, cy, v2::kLetraFila, val, 1, 0,
              sel, apagada, 400);   // valor nitido y separado de las flechas
    if (sel && (i == 0 || i == 2)) S::Arrows(dl, q.At(1022, cy - 26), q.At(1462, cy + 26), 40 * q.s, t);
  }
  // pie: ayuda de botones y el radar con las Esferas (no toca la carta)
  v2::BarraAyuda(dl, q, {{"A", T::T("Confirmar", "Confirm")}, {"B", T::T("Atrás", "Back")},
                         {"RS", T::T("Girar", "Rotate")}, {"LB", ""}, {"RB", T::T("Cambiar casa", "Change home")}},
                 980, 864);
  S::Area qr = q;   // dejar margen para la etiqueta larga en ingles y otros idiomas
  qr.p0.x -= 36 * q.s;
  qr.p1.x -= 36 * q.s;
  RadarV2(dl, qr, t, __builtin_popcount(unsigned(H::Esferas())), seis_filas ? 145 : 160, seis_filas ? 850 : 838);
  (void)p;
  (void)ahora;
}

}  // namespace
