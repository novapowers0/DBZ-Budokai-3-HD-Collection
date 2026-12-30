// SPDX-License-Identifier: MIT
// En la textura de combate 256x128, la cara ocupa 192x120 desde la esquina superior izquierda.
// Leer la forma por identidad del proveedor, sin pedir prestada una plaza ni usar la cara del anfitrión.
static ImTextureID CaraVuelo(const std::string& clave, int forma) {
  if (forma < 0 || forma >= 8 || !GraficosDisponiblesAR()) return {};
  const auto f = b3::ResolverLuchador(clave.c_str(), forma);
  if (!f.Disponible()) return {};
  if (!f.es_mod) {
    // El índice de campaña puede diferir del índice en el marcador de B3.
    // La franja de ojos no incluye la indumentaria del torso.
    const bool fusion = (f.id_b3 == 64 && clave == "gtx" && forma <= 2 && f.forma == forma + 3) ||
                        (f.id_b3 == 72 && clave == "vto" && forma <= 1 && f.forma == forma + 2) ||
                        (f.id_b3 == 68 && clave == "ggt" && forma == 0 && f.forma == 3);
    // SB2 M35/M36: las absorciones de Super Buu no se resuelven como forma de
    // combate (35/2 y 35/3 cuelgan la carga) y f.forma queda en 0. La franja de
    // ojos no enseña cuello ni torso: la cara base de 35 es compatible.
    const bool buu_base = clave == "bus" && forma > 0 && f.forma == 0;
    if ((f.id_b3 >= 44 && !fusion) || f.forma < 0 || f.forma >= 8 ||
        (forma && !f.forma && !buu_base)) return {};
    if (f.traje != 0 && (clave != "trf" || f.id_b3 != 8)) return {};
    auto nombre = "caras/" + std::to_string(f.id_b3);
    if (f.forma) nombre += "/f" + std::to_string(f.forma);
    const auto pic = st::Img(nombre.c_str());
    return pic.w == 256 && pic.h == 128 ? pic.tex : ImTextureID{};
  }
  const int fid = b3::HudProveedor(f.proveedor, forma);
  if (fid < 0) return {};
  auto* drawer = launcher::PreviewDrawer();
  if (!drawer) return {};
  using Tex = std::unique_ptr<rex::ui::ImmediateTexture>;
  struct Entrada { Tex tex; double reintentar = 0; };
  static std::map<std::pair<int,int>, Entrada> cache;
  static unsigned generacion = 0;
  if (generacion != GeneracionAR()) {
    cache.clear();
    generacion = GeneracionAR();
  }
  auto& slot = cache[{fid, forma}];
  if (!slot.tex && ImGui::GetTime() >= slot.reintentar) {
    slot.reintentar = ImGui::GetTime() + 2;
    // El montador guarda las entradas comunes en us para las dos regiones.
    const auto bytes = ingame::native_ui::LeerBancoHud(
        ModsRoot() / "_roster/us/data_cmn.afs" / std::to_string(fid) / "geom.bin", 4u << 20);
    const auto dds = ingame::native_ui::FormaHud(bytes, forma);
    ingame::native_ui::Image im;
    if (dds.size() != 131200 || dds[12] != 128 || dds[13] || dds[14] || dds[15] ||
        dds[16] || dds[17] != 1 || dds[18] || dds[19] || !ingame::native_ui::DecodificarDds(dds, im) || im.w != 256 || im.h != 128 ||
        im.rgba.size() != 256u * 128 * 4) return {};
    slot.tex = drawer->CreateTexture(256, 128, rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
    if (slot.tex) REXLOG_INFO("dbz3 AR: HUD vuelo {} forma={} proveedor={} cara={}", clave, forma, f.proveedor, fid);
  }
  return slot.tex ? reinterpret_cast<ImTextureID>(slot.tex.get()) : ImTextureID{};
}

static bool OjosVuelo(ImDrawList* dl, const std::string& clave, int forma, P centro, float ancho, bool rival,
                      const ImVec4* ventana = nullptr) {
  if (!dl || ancho <= 0 || clave.empty()) return false;
  if (ventana) {
    const ImVec2 p0(ventana->x, ventana->y), p1(ventana->z, ventana->w);
    dl->AddRectFilledMultiColor(p0, p1, IM_COL32(10, 92, 62, 255), IM_COL32(10, 92, 62, 255),
                                IM_COL32(96, 205, 150, 255), IM_COL32(96, 205, 150, 255));
    dl->PushClipRect(p0, p1, true);
    const bool hecho = OjosVuelo(dl, clave, forma, centro, ancho, rival);
    dl->PopClipRect();
    return hecho;
  }
  const auto tex = CaraVuelo(clave, forma);
  if (!tex) return false;
  // Encuadre 192 x 35,2 centrado en (96,60): la cara entera a lo ancho, con la escala de las franjas.
  const float h = ancho * 44 / 180;
  const float u0 = 0, u1 = 192.f / 256;
  ancho *= 192.f / 144;
  dl->AddImage(tex, {centro.x - ancho / 2, centro.y - h / 2}, {centro.x + ancho / 2, centro.y + h / 2},
               {rival ? u1 : u0, 42.4f / 128}, {rival ? u0 : u1, 77.6f / 128});
  return true;
}
