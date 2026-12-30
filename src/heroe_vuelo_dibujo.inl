// Sólo hilo ImGui. La malla y los clips se piden a las cachés asíncronas existentes.
void PintarViajeroDu(const ImGuiIO& io, const dbz3::vuelo_du::Figura& f) {
  const auto& m = f.piloto;
  if (!vuelo_du::Valida(m) || f.clip < 0 || f.clip > 5) return;
  const int fid = FidB3(m.id,0,0);
  auto mensaje = [&](const char* estado) {
    static const bool traza = std::getenv("DBZ3_TEST_VIAJERO_DU") != nullptr;
    static const char* ultimo = nullptr;
    static int anterior = -1;
    if (traza && (ultimo != estado || anterior != m.id)) {
      ultimo = estado; anterior = m.id;
      REXLOG_INFO("dbz3 viajero DU: id={} fid={} {} clip={} z={} fx={} fy={}",
                  m.id, fid, estado, f.clip, m.vista[14], m.fx, m.fy);
    }
  };
  if (fid < 0) return mensaje("sin modelo");
  const SkB3* cargado = nullptr;
  const int estado = SkEstadoCpu(fid, &cargado, IdFormaB3(m.id, 0));
  const auto* tk = BancoVueloAR(m.id, 0);
  if (estado != 2 || !cargado) return mensaje(estado == 1 ? "cargando malla" : "malla no disponible");
  const SkB3& sk = *cargado;
  if (!tk) return mensaje("banco AR no residente");
  if (!(sk.alto > 0 && std::isfinite(sk.alto)) || sk.malla.tris.empty() ||
      sk.tx.empty() || !std::all_of(sk.tx.begin(),sk.tx.end(),[](const auto& t){ return bool(t); }) ||
      tk->nb != sk.suf.size() || tk->nb != sk.esq.padre.size() || !tk->clip[f.clip].cuadros)
    return mensaje("recursos incompletos");

  const auto rect = dbz3::ingame::style::GuestImage(io);
  const auto tam = rect.Size();
  if (!(tam.x > 0 && tam.y > 0)) return;
  ps2::Camara cam;
  cam.ok = true;
  std::copy(m.vista.begin(),m.vista.end(),cam.m);
  cam.h = {tam.x*.5f,tam.y*.5f};
  cam.c = {rect.p0.x+cam.h.x,rect.p0.y+cam.h.y};
  cam.fov = 1.570796327f;
  cam.foco_x = cam.h.x*m.fx;
  cam.foco_y = cam.h.y*m.fy;
  std::array<float, 3> punto;
  if (!vuelo_du::PosicionEnVuelo(f, punto)) return mensaje("sin espacio junto al piloto");
  const ps2::V3 pos{punto[0], punto[1], punto[2]};
  ImVec2 centro, origen;
  float k = 0, k0 = 0;
  if (!cam.P({pos.x,pos.y+9,pos.z},centro,k) || !cam.P({0,9,0},origen,k0) ||
      k*20 > tam.y*.51f || centro.x-origen.x < 9*(k+k0)*cam.foco_x/cam.foco_y ||
      centro.x+11*k*cam.foco_x/cam.foco_y > rect.p1.x || centro.y-12*k < rect.p0.y ||
      centro.y+12*k > rect.p1.y) return mensaje("sin margen en camara");

  static ps2::Escena escena;
  escena.Empezar();
  if (!PosarFiguraLista(&escena,cam,&sk,tk,pos,19.6f,f.giro,f.clip,f.tiempo,0,-1,
                        f.previo,f.anterior,f.mezcla) || !escena.Cuantos()) return mensaje("sin triangulos");
  auto* dl = ImGui::GetBackgroundDrawList();
  heroe::tandas::Preparar(dl);
  const auto flags = dl->Flags;
  dl->PushClipRect(rect.p0,rect.p1,true);
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  escena.Pintar(dl);
  dl->Flags = flags;
  dl->PopClipRect();
  mensaje(escena.Pintados() ? "dibujado" : "recortado");
}
