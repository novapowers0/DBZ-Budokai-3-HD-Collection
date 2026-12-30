// Incluido después de CAC12. Una página de 4 x 2. El cursor trabaja con una copia;
// se restauran ficha e índices del anfitrión antes de tramitar el siguiente botón.
namespace {
constexpr int kCols100 = 4, kPagina100 = kCols100 * 2;
struct Opcion100 {
  std::string nombre, args, clave;
  int cuerpo, traje;
  C::Heroe ficha;
  bool miniatura_vista = false;
};
struct GaleriaCac100 {
  bool selector25=false, confirmar25=false;
  EsperaModelo25 espera25;
  bool abierta = false;
  int sel = 0;
  std::string zona;
  std::vector<Opcion100> opciones;
} g_galeria;

bool EsGaleria100(int f) {
  if (FilaCola31(f)) return false;
  return Fila25(f) || Grupo20(f)>=0 || Plantilla100(f) || (g_edit ? f == 0 || f == 3 : ZonaB3Fila(f) >= 0);
}
bool TieneOpciones100(int f) {
  if (FilaCola31(f)) return true;
  const int grupo=Grupo20(f);
  if (grupo==MO::Modelo) return true;
  if (Activo20()) {
    if (ConTaller25() && g_edit && grupo<0 && (f==1 || f==2 || f==4 || f==5)) return false;
    // La fila de traje no es un tinte. Mantener el acceso a la ropa del cuerpo modular.
    if (!g_edit && f == 0 && TituloCac12() && VestuarioPropio()) return true;
    // Conservar los accesos de Traje. En Lince el peinado nuevo se elige en Rostro.
    if (!g_edit && grupo==MO::Cabeza && Banco20().menu==29) return false;
    if (grupo>=0) return Banco20().HayOpciones(Ficha().mod20,grupo);
    if (g_edit) return Banco20().ColorRostro(Ficha().mod20,f);
    if (EsFilaFormaCac2(f)) return Banco20().menu==0 && Banco20().Admite(Ficha().mod20);
    return Banco20().Tinte(Ficha().mod20,f) || (f>=FilaUtilidadesCac2() && !EsFilaFormaCac2(f));
  }
  if (g_edit) return true;
  if (EsFilaQuitar(f)) return TirasActuales().base > 0;
  if (EsFilaMechon(f)) return !TirasActuales().mechones.empty();
  if (EsFilaEnt(f)) return !TcLista().empty();
  const int z = ZonaB3Fila(f);
  if (z < 0 || RazaB3UI()) return true;
  if (z < 5) return PiezaB3(Ficha(), z) >= 0 || !OpcionesB3(z).empty();
  // Las capas antiguas se pueden retirar aunque el donante ya no sea válido.
  // En las vacías sólo ofrecer una sustitución con destino aprobado para ese traje.
  if (Ficha().capas[z - 5].fid >= 0) return true;
  if (z > 5 && Ficha().capas[z - 6].fid < 0) return false;
  return !OpcionesB3(0).empty() || !OpcionesB3(4).empty() || DonantesPeloCac2();
}
void Nombrar100(int f, std::string& et, std::string& val) {
  if (Fila25(f) || Grupo20(f)>=0) return;
  if (val == "Base") val = T::T("Original", "Original");
  if (g_edit && f == 0 && Ficha().pelo_fid_cac2 >= 0)
    for (auto [fid, n] : kPelosCac2) if (Ficha().pelo_fid_cac2 == fid) val = n;
  if (EsFilaQuitar(f)) {
    et = T::T("Detalle señalado", "Highlighted detail");
    val = (Ocultas() >> std::clamp(g_parte, 0, 63) & 1) ? T::T("Mostrar", "Show") : T::T("Ocultar", "Hide");
  }
  if (EsFilaMechon(f)) {
    et = T::T("Mechón señalado", "Highlighted strand");
    const auto& ids = TirasActuales().mechones;
    val = !ids.empty() && MechonQuitado(ids[std::min(size_t(g_mechon), ids.size()-1)]) ? T::T("Mostrar", "Show") : T::T("Ocultar", "Hide");
  }
  if (!g_edit && !RazaB3UI() && ZonaB3Fila(f) >= 5) {
    et = T::T("Sustitución ", "Replacement ") + std::string(1, char('A' + ZonaB3Fila(f) - 5));
    if (Ficha().capas[ZonaB3Fila(f)-5].fid < 0) val = T::T("Elegir pieza", "Choose part");
  }
}

void Sincronizar100() {
  g_tc.clear(); g_tc_txt.clear(); TcSincronizar(Ficha());
  g_forma_cac2 = g_mechon = g_parte = 0;
  g_codigo_ficha.clear(); g_codigo_texto.clear(); g_receta_armada = -1;
  g_parpadeo = false; g_parpadeo_mechon = -1;
  PedirVista(H::Cuerpo(), H::Traje());
}
bool GuardarModelo100(bool* cargando) {
  if (cargando) *cargando=false;
  const int id = H::Cuerpo(), tr = H::Traje();
  if (Activo20() && !MO::Vigente(id,tr,Ficha())) {
    g_z.aviso=AvisoBanco20(T::T("Falta el proveedor. Elige Clásico o cancela.","Missing provider. Choose Classic or cancel."));
    return false;
  }
  if (REXCVAR_QUERY(bool, dbz3_cac100_piezas) && !Ficha().cac100.empty() && !Z::Disponible(Ficha().cac100, id, tr)) {
    g_z.aviso = T::T("Falta la plantilla validada de este traje.", "The validated template for this outfit is missing.");
    return false;
  }
  if (ConTaller25()) {
    T25::Modelo vigente;
    vigente.clave=std::string(MO::Taller(Ficha()));
    if (!T25::Material(Juego()/"cac_taller20",vigente,true) ||
        vigente.cuerpo!=id || vigente.receta!=MO::Normalizar(Ficha().mod20)) {
      g_z.aviso=T::T("Faltan archivos de este modelo del Taller. Tu ficha sigue intacta.",
                    "Workshop model files are missing. Your character is unchanged.");
      return false;
    }
  }
  if (H::FichaNativa() && !H::PosturaCac18()) return true;
  const auto k = ClaveFicha(ArgsVista(id, tr));
  const auto* tope = TopeClave(k);
  if (Fallida(k) || (tope && tope->excedido)) {
    g_z.aviso = ConTaller25() && !Ficha().tintes25.empty() ?
        T::T("Ese tinte no se puede aplicar a esta zona. Ajusta el color o pulsa B.",
             "This dye cannot be applied to this zone. Adjust it or press B.") :
        T::T("No se puede usar esta combinación. Cambia la pieza.", "This combination cannot be used. Change the part.");
    return false;
  }
  if (!MallaFicha(id, tr, Ficha(), dbz3::RelojT(ImGui::GetTime()), ConTaller25()) || (!tope && TopeRealCac13(Ficha()))) {
    if (cargando) *cargando=true;
    g_z.aviso = T::T("Vuelve a confirmar cuando aparezca el guerrero.", "Confirm again when your warrior appears.");
    return false;
  }
  return true;
}
bool Guardar100() { return GuardarModelo100(nullptr); }
bool ConfirmarVista25(EsperaModelo25& espera) {
  const double ahora=ImGui::GetTime();
  if (espera.Activa()) {
    if (ahora >= espera.limite) {
      espera={};
      g_z.aviso=T::T("La vista está tardando. A reintenta. B cancela.",
                    "The preview is taking a while. A retries. B cancels.");
      return false;
    }
    if (ahora < espera.comprobar) return false;
    espera.comprobar=ahora+0.15;
    // Mientras se genera, evitar leer y validar todos los modelos cada cuadro.
    const int id=H::Cuerpo(), tr=H::Traje();
    const auto clave=ClaveFicha(ArgsVista(id,tr));
    const auto* tope=TopeClave(clave);
    if (!Fallida(clave) && (!tope || !tope->excedido) &&
        !MallaFicha(id,tr,Ficha(),dbz3::RelojT(ahora),true)) return false;
  }
  bool cargando=false;
  const bool aceptar=GuardarModelo100(&cargando);
  if (!cargando) espera={};
  else {
    if (!espera.Activa()) espera={ahora+20.0,ahora+0.15};
    g_z.aviso=T::T("Preparando la vista. Se aplicará al terminar. B cancela.",
                  "Preparing the preview. It will apply when ready. B cancels.");
  }
  return aceptar;
}
void Recordar100(const C::Hsv& c) {
  if (!c.h && !c.s && !c.v) return;
  auto& v = g_z.recientes;
  std::erase_if(v, [&](const C::Hsv& x) { return x.h == c.h && x.s == c.s && x.v == c.v; });
  v.insert(v.begin(), c);
  if (v.size() > 5) v.pop_back();
  g_z.reciente = 0;
}
void AbrirGaleria100() {
  auto& g = g_galeria;
  g = {};
  const auto& h = Ficha();
  if (Fila25(g_fila)) {
    g_z.indice25=T25::Leer(Juego()/"cac_taller20");
    const auto& lista=g_z.indice25.modelos;
    if (lista.empty()) {
      g_z.aviso=T::T("Faltan modelos o el índice del Taller. Usa Plantilla.",
                     "Missing models or Workshop index. Use Template.");
      return;
    }
    if (const auto* actual=Identidad25(h)) g.sel=int(actual-lista.data());
    g.abierta=g.selector25=true;
    g_azar_candidato.reset();
    g_parpadeo=false; g_parpadeo_mechon=-1;
    return;
  }
  const int id = H::Cuerpo(), tr = H::Traje(), zona = ZonaB3Fila(g_fila);
  g.zona = TextosFila(g_fila).et;
  const auto actual = ArgsVista(id, tr);
  std::set<std::string> unicas;
  auto poner = [&](std::string nombre, C::Heroe opcion, int cuerpo, int traje) {
    auto args = ArgsVista(cuerpo, traje, &opcion);
    if (!unicas.insert(args).second) return;
    if (args == actual) g.sel = int(g.opciones.size());
    g.opciones.push_back({std::move(nombre), args, ClaveFicha(args), cuerpo, traje, std::move(opcion)});
  };
  if (const int k=Grupo20(g_fila); k>=0) {
    if (!Banco20() && h.mod20.empty()) {
      g_z.aviso=T::T("Falta el proveedor. Revisa el banco local.","Missing provider. Check the local files.");
      return;
    }
    if (k==MO::Modelo && h.cac100.empty())
      for (const auto& t : MO::Talleres(id,tr)) {
        const auto* catalogo=g_z.indice25.Buscar(t.clave);
        if (!catalogo && g_z.indice25.retiradas.count(t.clave) && MO::Taller(h)!=t.clave) continue;  // version antigua, salvo la puesta
        if (catalogo) {
          const auto* actual25=Identidad25(h);
          if (actual25 ? actual25->familia!=catalogo->familia || actual25->femenino!=catalogo->femenino :
                         MO::Familia(id)!=T25::familias[catalogo->familia].id)
            continue;  // cambiar de raza o cuerpo siempre pasa por el selector
        }
        auto x = h;
        x.mod20 = t.receta;
        if (MO::Taller(x)!=t.clave) x.tintes25.clear();
        x.taller20 = t.clave + ":" + t.receta;
        std::fill_n(x.parte,4,C::Hsv{});  // sus colores ya están en el modelo
        x.ojos_c = x.pelo_c1 = {};
        poner(T25::NombreVisible(catalogo ? catalogo->nombre : t.nombre),std::move(x),id,tr);
      }
    MO::Opciones(Banco20(),h,k,std::string(T::LangCode())!="es",
      [&](std::string n,C::Heroe x) {
        if (k==MO::Modelo) { x.taller20.clear(); x.tintes25.clear(); }  // las plantillas de siempre, sin el modelo del taller
        if (n.find(" · ")!=std::string::npos) n=T25::NombreVisible(n);  // "Alisio · Marfil"
        poner(std::move(n),std::move(x),id,tr);
      });
  } else if (Plantilla100(g_fila)) {
    for (const auto& e : g_z.plantillas) {
      // El cuerpo de destino también participa en la política local de montaje.
      const auto s = Z::Capturar();
      if (H::PonerCuerpo(e.cuerpo, e.traje, false)) {
        C::Heroe limpio{};
        limpio.cac100 = Z::Codigo(e.id);
        poner(e.nombre, std::move(limpio), e.cuerpo, e.traje);
      }
      Z::Restaurar(s);
    }
  } else if ((g_fila == 0 && PeinadoRaza()) ||
             (RazaB3UI() && zona >= dbz3::razas_b3::Numero(RazaB3UI()))) {
    const int fp = g_edit ? PeinadoRaza() : FamPropia();
    const int k = g_edit ? 0 : zona - dbz3::razas_b3::Numero(RazaB3UI());
    const auto& z = dbz3::piezas_raza::ZonaDe(fp, k);
    // Partir siempre del original. Una opción que retira un tocado o una
    // capa no debe alterar lo que se enseña en las demás casillas.
    poner(T::T("Actual", "Current"), h, id, tr);
    for (int i = 0; i <= z.n; ++i) {
      auto x = h;
      if (z.slot < 0) dbz3::piezas_raza::Vestir(fp, x.orig, i);
      else dbz3::piezas_raza::Equipar(fp, x.orig, z.slot, i);
      auto nombre = std::string(T::T(dbz3::piezas_raza::Nombre(fp, x.orig, k, false).c_str(), dbz3::piezas_raza::Nombre(fp, x.orig, k, true).c_str()));
      poner(i ? nombre : T::T("Base", "Base"), std::move(x), id, tr);
    }
  } else if (g_edit) {
    const bool pelo = g_fila == 0;
    const int extra = pelo && PeloComunCac2() && DonantesPeloCac2() ? int(std::size(kPelosCac2)) : 0;
    for (int i = 0; i < (pelo ? kNumPelos + extra : kNumRostros); ++i) {
      auto x = h;
      const char* nombre;
      if (pelo) {
        x.pelo = i < kNumPelos ? i : 0;
        x.pelo_fid_cac2 = i < kNumPelos ? -1 : kPelosCac2[i-kNumPelos].first;
        nombre = i < kNumPelos ? kPelosNativos[i] : kPelosCac2[i-kNumPelos].second;
        for (auto& c : x.capas) if (c.parte == 0) c = {};
      } else {
        x.cara = i;
        nombre = T::T(kRostros[i][0], kRostros[i][1]);
      }
      if (!i || *nombre) poner(i ? nombre : T::T("Original", "Original"), std::move(x), id, tr);
    }
  } else if (RazaB3UI()) {
    auto x = h;
    for (int i = 0; i < 64; ++i) {
      const int raza = RazaB3UI();
      auto nombre = dbz3::razas_b3::Nombre(raza, x.b3_piezas, zona);
      const auto n = g.opciones.size();
      poner(nombre == "Base" ? T::T("Original", "Original") : nombre, x, id, tr);
      if (n == g.opciones.size()) break;
      dbz3::razas_b3::Cambiar(raza, x.b3_piezas, zona, 1);
    }
  } else if (zona >= 0 && zona < 5) {
    auto x = h;
    PiezaB3(x, zona) = -1;
    poner(T::T("Original", "Original"), x, id, tr);
    for (const auto& d : OpcionesB3(zona)) {
      if (!d.aprobada) continue;
      PiezaB3(x, zona) = d.fid;
      for (auto& c : x.capas) if ((zona == 0 && (c.parte == 1 || c.parte == 2)) || (zona == 4 && c.parte == 3)) c = {};
      poner(d.nombre, x, id, tr);
    }
  } else if (zona >= 5 && zona < 5 + C::kNumCapas) {
    const int slot = zona - 5;
    auto sin = h; sin.capas[slot] = {};
    poner(T::T("Ninguna", "None"), sin, id, tr);
    auto sustituir = [&](int fid, int parte, const std::string& nombre) {
      if (fid == 394 && parte == 0) return;
      if (!parte && H::Cuerpo() == 33) return;   // PIEZAS33: sobre Cell un pelo ajeno sale roto
      auto x = sin;
      if (!parte) { x.pelo = 0; x.pelo_fid_cac2 = -1; }
      else PiezaB3(x, parte == 3 ? 4 : 0) = -1;
      for (auto& c : x.capas) if (c.parte == parte || ((c.parte == 1 || c.parte == 2) && (parte == 1 || parte == 2))) c = {};
      x.capas[slot] = {fid, parte};
      if (h.capas[slot].fid == fid && h.capas[slot].parte == parte) x.capas[slot] = h.capas[slot];
      poner(nombre + " · " + T::T(kCapaParteEs[parte], kCapaParteEn[parte]), std::move(x), id, tr);
    };
    if (DonantesPeloCac2()) for (auto [fid, n] : kPelosCac2) sustituir(fid, 0, n);
    for (int z : {0, 4}) for (const auto& d : OpcionesB3(z)) if (d.aprobada) sustituir(d.fid, z ? 3 : 1, d.nombre);
  }
  std::map<std::string, int> repetidos;   // dos plantillas con el mismo nombre se numeran
  for (auto& o : g.opciones)
    if (const int n = ++repetidos[o.nombre]; n > 1 && !o.nombre.empty()) o.nombre += " " + Num(n);
  g.abierta = !g.opciones.empty();
  g_azar_candidato.reset();
  g_parpadeo = false; g_parpadeo_mechon = -1;
  REXLOG_INFO("dbz3 heroe: CAC100 galeria {} ({} opciones)", g.zona, g.opciones.size());
}

bool Click100(const S::Area& q, float x, float y, float w, float h) {
  return ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(q.At(x,y), q.At(x+w,y+h), false);
}
void Entrada100(const S::Area& a, uint16_t& p) {
  // El despachador en modos.cpp ya reproduce el sonido para mando/teclado.
  if (p) return;
  const auto q = v2::Lienzo(a);
  if (ImGui::IsMouseClicked(1)) p = kB;
  else if (!g_nom_abierto && !g_imp_abierto && !g_cac12 && !g_galeria.abierta && g_z.salida < 0 && ImGui::IsMouseClicked(0)) {
    constexpr float x = v2::kPanX0, w = v2::kPanX1 - x, y = v2::kPanY0;
    if (g_panel >= 0) {
      for (int i = 0; i < 3; ++i) if (Click100(q, x+30, y+134+97.5f*i, w-60, 85)) {
        g_canal = i; p = ImGui::GetIO().MousePos.x < q.At(x+525,0).x ? kLeft : kRight;
      }
      for (int i = 0; i < kNumRapidosV2; ++i) if (Click100(q, x+46+65*i, y+480, 60, 60)) {
        g_canal = 3; g_rapido_v2 = i; p = kA;
      }
      for (int i = 0; i < int(g_z.recientes.size()); ++i) if (Click100(q, x+493+58*i, y+78, 50, 50)) {
        g_canal = 4; g_z.reciente = i; p = kA;
      }
      if (Click100(q, x+30, y+30, 240, 56)) p = kA;
    } else {
      // Respetar el ancho de las pestañas visibles, igual que ListaV2.
      const bool hayColor = Colores20();
      const float paso = w / float(std::size(kTabsCac2) - int(!hayColor));
      int visible = 0;
      for (int k = 0; k < int(std::size(kTabsCac2)); ++k) {
        if (k == 1 && !hayColor) continue;
        const float izq = x + visible++ * paso;
        if (!Click100(q,izq,y,paso,42)) continue;
        g_tab_cac2 = k; g_edit = k == 2; g_fila = k == 3 ? FilaReceta() : -1; g_receta_armada = -1; g_codigo_ficha.clear();
        g_ayuda_v2 = 0; g_z.aviso.clear(); dbz3::hub::QueueSe(2); return;
      }
      const auto filas = FilasPestanaCac2();
      const float alto = std::min(55.f, 500.f / std::max(1,int(filas.size())));
      for (int i = 0; i < int(filas.size()); ++i) if (Click100(q, x+28, y+60+i*alto, w-53, alto)) {
        g_fila = filas[i];
        const auto mx = ImGui::GetIO().MousePos.x;
        p = mx < q.At(x+85,0).x ? kLeft : mx > q.At(x+w-85,0).x ? kRight : kA;
      }
      if (Click100(q,88,780,450,102)) p = kX;
    }
  }
  if (p) dbz3::hub::QueueSe(p == kB ? 5 : p == kA ? 3 : 2);
}

#include "heroe_taller25.inl"
void Galeria100(ImDrawList* dl, const S::Area& a, float t, uint16_t p, double ahora) {
  if (g_galeria.selector25) { Selector25(dl,a,t,p); return; }
  auto& g = g_galeria;
  const auto q = v2::Lienzo(a);
  constexpr float x = v2::kPanX0, w = v2::kPanX1-x, y = v2::kPanY0;
  const int n = int(g.opciones.size());
  if ((p & kB) || !n) {
    g = {};
    g_z.aviso.clear();
    PedirVista(H::Cuerpo(), H::Traje());
    DibujarCreadorV2(dl,a,t);
    return;
  }
  const bool unaFila = n <= kCols100 && Grupo20(g_fila) >= 0;
  // Cinco o seis plantillas caben en dos filas de tres. Con cinco, las dos de abajo
  // quedan juntas y centradas. Usar los mismos límites para dibujar y para el ratón.
  const bool dosFilas = Grupo20(g_fila) == MO::Modelo && (n == 5 || n == 6);
  const int cols = dosFilas ? 3 : kCols100;
  const float paso = (w-60)/(unaFila ? n : cols);
  auto izquierda = [&](int k) {
    const float margen = dosFilas && n == 5 && k >= cols ? .5f : 0.f;
    return x + 30 + (k % cols + margen) * paso;
  };
  const float radio = unaFila ? std::min(151.f, paso * .48f) : 75.f;
  const float filaY = unaFila ? 273.f : 170.f;
  int nuevo = Z::Mover(g.sel, n, cols, !!(p&kRight)-!!(p&kLeft), !!(p&kDown)-!!(p&kUp));
  const int paginas = (n+kPagina100-1)/kPagina100;
  int salto = !!(p&kRb)-!!(p&kLb);
  if (Click100(q,x+20,y+25,90,60)) salto = -1;
  if (Click100(q,x+w-110,y+25,90,60)) salto = 1;
  if (salto) nuevo = std::min(n-1, ((g.sel/kPagina100+paginas+salto)%paginas)*kPagina100 + g.sel%kPagina100);
  const int ini = nuevo/kPagina100*kPagina100, fin = std::min(n,ini+kPagina100);
  for (int i = ini; i < fin; ++i) {
    const int k = i-ini;
    if (Click100(q,izquierda(k),y+filaY-radio-5+k/cols*205,paso,2*radio+55)) {
      if (g.sel == i) p |= kA;
      nuevo = i; dbz3::hub::QueueSe(p & kA ? 3 : 2);
    }
  }
  if (nuevo != g.sel) {
    g_z.aviso.clear();
    g.confirmar25=false;
    g.espera25={};
  }
  g.sel = nuevo;
  auto& op = g.opciones[nuevo];
  const bool plantilla = Plantilla100(g_fila), entero = plantilla || Grupo20(g_fila)==MO::Modelo;
  v2::Titulo(dl,q,g.zona.c_str());
  const auto session = Z::Capturar();
  std::swap(op.ficha, Ficha());
  if (plantilla) H::PonerCuerpo(op.cuerpo,op.traje,false);
  const bool fallo20 = !plantilla && (!op.ficha.mod20.empty() || !Ficha().mod20.empty()) && Fallida(op.clave);
  const bool dejaTaller = !MO::Taller(op.ficha).empty() && (plantilla || MO::Taller(Ficha()).empty());
  bool aceptar=false;
  if (!fallo20 && ((p&kA) || g.espera25.Activa())) {
    if (dejaTaller && !g.confirmar25) {
      g.confirmar25=true;
      g_z.aviso=plantilla ?
        T::T("Reemplaza el modelo y los tintes. Puede gastar un deseo. A confirma. B cancela.",
             "Replaces the model and dyes. May spend a wish. A confirms. B cancels.") :
        T::T("Cambiar a piezas sustituye el modelo y los tintes. A confirma. B cancela.",
             "Switching to parts replaces the model and dyes. A confirms. B cancels.");
    } else aceptar=(dejaTaller || ConTaller25()) ? ConfirmarVista25(g.espera25) : Guardar100();
  }
  if (fallo20) g.espera25={};
  if (!fallo20) FiguraV2(dl,q,!entero,true,nullptr,entero);   // un modelo se ve de cuerpo entero
  Z::Restaurar(session);
  std::swap(op.ficha, Ficha());
  if (fallo20) {
    g_z.aviso=T::T("No se pudo montar la pieza. Se conserva tu selección.","Could not build this part. Your selection is unchanged.");
    FiguraV2(dl,q,true,true);
  }
  if (aceptar) {
    if (plantilla) {
      // AplicarFicha comprueba el deseo una sola vez, nunca al mover el cursor.
      if (!H::AplicarFicha("cuerpo=" + Num(op.cuerpo) + ";traje=" + Num(op.traje) + ";cac100=" + op.ficha.cac100))
        g_z.aviso = T::T("Comprueba la plantilla y el deseo de cambio de cuerpo.", "Check the template and your body-change wish.");
      else {
        g_historial_creador.reset();
        Sincronizar100(); g = {}; return;
      }
    } else {
      std::optional<C::AspectoCreador> antes;
      if (g_historial_creador) antes.emplace(Ficha(),H::Traje());
      const bool modelo20 = Grupo20(g_fila)==MO::Modelo;
      Ficha() = std::move(op.ficha);
      if (modelo20 && !g_edit) g_fila = Activo20() ? 5 : 4+NumPiezasB3();
      RegistrarAspecto(antes,Ficha()); Sincronizar100(); g = {}; return;
    }
  }
  v2::Panel(dl,q,x,y,x+w,y+595);
  v2::Texto(dl,q,x+w/2,y+52,32,op.nombre,1,2,false,false,w-265);
  if (paginas > 1) S::Arrows(dl,q.At(x+55,y+34),q.At(x+w-55,y+70),36*q.s,t);
  // Una petición en frío de la página visible. En el vestuario, empezar
  // por la ficha que también pide el guerrero grande.
  bool ocupado = HayMiniatura();
  const int primera = op.ficha.vestuario.empty() ? ini : nuevo;
  for (int j = 0; j < fin - ini; ++j) {
    const int i = ini + (primera - ini + j) % (fin - ini);
    auto& o = g.opciones[i];
    const int k = i-ini;
    const float cx = izquierda(k)+.5f*paso, cy = y+filaY+k/cols*205;
    const auto ruta = Vistas() / (o.clave+".png");
    const S::Pic pic = PicPng(ruta,ahora);
    if (i == g.sel) v2::Franja(dl,q,cx-paso/2,cy-radio-5,cx+paso/2,cy+radio+42,t);
    if (pic) {
      if (std::getenv("DBZ3_TEST_HEROE_PANTALLA") && Grupo20(g_fila)==MO::Modelo && !o.miniatura_vista) {
        REXLOG_INFO("dbz3 heroe: miniatura de plantilla {} lista ({})", o.nombre, o.clave);
        o.miniatura_vista = true;
      }
      const float lado = std::min(pic.w,pic.h);
      const int z = ZonaB3Fila(g_fila);
      // Las filas de raza no siguen el orden torso/piernas/guantes/botas.
      // Un conjunto se ve entero y un peinado se encuadra desde la coronilla.
      const int raza = RazaB3UI();
      const int grupo=Grupo20(g_fila);
      const int kRaza = raza && grupo<0 ? z - dbz3::razas_b3::Numero(raza) : -1;
      const int slot = kRaza >= 0 ? dbz3::piezas_raza::ZonaDe(FamPropia(), kRaza).slot : -1;
      const bool cabeza = grupo==MO::Cabeza || grupo==MO::Rostro ||
                          (grupo==MO::Cola && Banco20().menu==35) || g_edit || slot == 0 || slot == 1;
      const bool entero = plantilla || (!cabeza && (grupo>=0 || (raza && (slot < 0 || slot >= 3))));
      const float margen = entero ? 0.f : cabeza ? .56f : .32f;
      const float top = cabeza || entero ? 0.f : !raza && (z == 1 || z == 3) ? margen : .08f;
      const float u = lado*margen*.5f, v = lado*top;
      S::DrawPic(dl,pic,q.At(cx-radio,cy-radio),q.At(cx+radio,cy+radio),ImVec4(u,v,lado-u,v+lado-2*u));
    } else {
      const bool error = Fallida(o.clave) || Fallida("mini_"+o.clave);
      v2::Texto(dl,q,cx,cy,26,error ? T::T("Sin vista", "No preview") : "…",1,1);
      // La elegida la prepara ya el guerrero grande, con su imagen.
      if (!ocupado && !error && !EnMarcha(o.clave) && (i != g.sel || o.clave != g_ficha_clave)) {
        std::error_code ec;
        if (!fs::exists(ruta,ec)) {
          GenerarVistaFicha("mini_"+o.clave, o.clave, o.args, ruta);
          ocupado = true;
        }
      }
    }
    v2::Texto(dl,q,cx,cy+radio+18,unaFila ? 27 : 23,o.nombre,1,i==g.sel ? 2 : 0,false,false,paso-12);
  }
  v2::Texto(dl,q,x+w/2,y+544,25,Num(ini/kPagina100+1)+" / "+Num(paginas),1,1);
  v2::Explicacion(dl,q,x,y+615,x+w,!g_z.aviso.empty() ? g_z.aviso : plantilla ?
      T::T("A: usar como punto de partida. Cambiar de cuerpo puede gastar un deseo.","A: start with this look. Changing body may cost a wish.") :
      !MO::Taller(Ficha()).empty() && op.args.find(";taller20=")==std::string::npos ?
        T::T("A quita el modelo del Taller. B conserva tu selección.",
             "A removes the Workshop model. B keeps your selection.") :
      Grupo20(g_fila)==MO::Modelo && op.args.find(";taller20=")!=std::string::npos ?
        T::T("Modelo completo del Taller. Usa Colores para teñirlo por zonas.",
             "Full Workshop model. Use Colors to dye individual areas.") :
      Grupo20(g_fila)==MO::Modelo ?
        (MO::BuscaEstiloHumano(op.ficha.mod20)
          ? T::T("Conserva la cara y el pelo. Cambia las prendas y los colores en Vestuario.",
                 "Keeps this face and hair. Change clothes and colors in Wardrobe.")
          : T::T("Elige un aspecto inicial. Después puedes cambiar cada pieza.","Choose a starting look. Then change each part.")) :
      Grupo20(g_fila)>=0 ?
        T::T("A cambia solo esta pieza. B cancela la prueba.","A changes only this part. B cancels the preview.") :
        T::T("Compara las piezas. B recupera el aspecto anterior.","Compare parts. B restores the previous look."),2);
  v2::BarraAyuda(dl,q,{{"LB",""},{"RB",T::T("Página","Page")},{"LT",""},{"RT",T::T("Girar","Turn")},{"A",g.confirmar25 ? T::T("Confirmar","Confirm") : T::T("Usar","Apply")},{"B",T::T("Cancelar","Cancel")}});
}

int Salir100(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const auto q = v2::Lienzo(a);
  auto& sel = g_z.salida;
  if (p & kB) { sel = -1; return 2; }
  sel = Z::Mover(sel,3,1,0,!!(p&kDown)-!!(p&kUp));
  const char* opciones[] = {T::T("Guardar y salir","Save and exit"), T::T("Salir sin guardar","Discard changes"), T::T("Seguir editando","Keep editing")};
  constexpr float x = v2::kPanX0, r = v2::kPanX1;
  v2::Titulo(dl,q,T::T("Crear héroe","Create hero"));
  FiguraV2(dl,q,true,true);
  v2::Panel(dl,q,x,215,r,610);
  v2::Texto(dl,q,x+55,281,34,T::T("Tienes cambios sin guardar.","You have unsaved changes."),0,2);
  for (int i = 0; i < 3; ++i) {
    float cy = 370+82*i;
    if (Click100(q,x+30,cy-36,r-x-60,72)) { sel=i; p |= kA; dbz3::hub::QueueSe(3); }
    if (sel == i) v2::Franja(dl,q,x+30,cy-36,r-30,cy+36,t);
    v2::Etiqueta(dl,q,x+60,cy,v2::kLetraFila,opciones[i],sel == i);
  }
  v2::BarraAyuda(dl,q,{{"A",T::T("Aceptar","OK")},{"B",T::T("Seguir editando","Keep editing")}});
  if (!(p & kA)) return -1;
  const int resultado = sel; sel = -1; return resultado;
}
} // namespace
